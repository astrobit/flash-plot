/*
   flash-plot

   Plots one variable from a series of FLASH checkpoint files against position,
   radius, or another variable. Produces SVG plots, a movie, or both.

   Checkpoint files are looked up in the current directory and must be named
   <prefix>_hdf5_chk_<number>. Making a movie requires ImageMagick ("magick").

   Required options:
     --prefix, -p <prefix>      Prefix of the checkpoint files
     --y-axis <var>             Variable to plot
     --svg and/or --movie       What to produce; with neither, nothing is made

   SVG options (one of these is required with --svg):
     --svg-num <num>            Plot only this checkpoint file number
     --svg-all                  Plot every checkpoint file

   Movie options:
     --movie-start <num>        First checkpoint file number (default 0)
     --movie-end <num>          Last checkpoint file number (default: largest)

   Axis options:
     --x-axis <var>             x, y, z, r (radius; default), or a variable name
     --x-axis-title <text>      Axis titles; the defaults are based on what is
     --y-axis-title <text>        being plotted
     --x-axis-log               Use a logarithmic axis
     --y-axis-log
     --show-extents             Also plot the minimum (blue) and maximum (red)
                                  value found at each x position

   Data selection (at most two may be combined):
     --x-cut, --y-cut, --z-cut, --r-cut <value>
                                Only use cells that lie at this coordinate

   --debug                      Print extra progress information

   How it works:
     1. Find the checkpoint files that were asked for.
     2. Read all of them once to find axis limits, so that every plot (and every
        movie frame) uses the same scale.
     3. Read them again, average the cells that share a horizontal pixel, and
        write one SVG per file.
     4. For a movie, combine the SVGs using ImageMagick and delete the
        temporary ones.

   Exit codes:
     0  success
     1  no y-axis given
     2  no file prefix given
     3  --svg given without a file number, 
     4  not enough checkpoint files to make a movie
     5  too many cuts given
     6  a variable was not found

*/

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <xflash.h>
#include <svg_plot.h>
#include <xstdlib.h>

namespace fs = std::filesystem;

// Width in pixels of the plotting area within the SVG. Data is averaged down to
// one point per pixel, since finer detail would not be visible.
static const double PLOT_WIDTH_PIXELS = 547.0;

// Approximate width in pixels of a character in the time label.
static const double LABEL_CHAR_WIDTH_PIXELS = 10.0;

// Text between the prefix and the number in a checkpoint file's name.
static const char * const CHECKPOINT_TAG = "_hdf5_chk";

static const unsigned int NO_VARIABLE = std::numeric_limits<unsigned int>::max();


// ----------------------------------------------------------------------------
// Types
// ----------------------------------------------------------------------------

// What is plotted along the x-axis.
enum class X_Axis_Type
{
    X,
    Y,
    Z,
    Radius,
    Variable    // a variable from the file, rather than a spatial coordinate
};

// An optional restriction of the data to cells at one value of a coordinate.
struct Cut
{
    bool bSelected = false;
    double dValue = 0.0;

    void Read_Option(xstdlib::command_line_parse & cCLO, const std::string & sOption)
    {
        bSelected = cCLO.Key_Exists(sOption);
        if (bSelected)
            dValue = cCLO.Get_Key_Value_Double(sOption);
    }

    // True if a cell with this center and width contains the cut value. Always
    // true if the cut is not in use.
    bool Test(double i_dCenter, double i_dWidth) const
    {
        return !bSelected || std::abs(dValue - i_dCenter) < (0.5 * i_dWidth);
    }
};

// Everything requested on the command line.
struct Plot_Options
{
    std::string sPrefix;

    X_Axis_Type eX_Axis = X_Axis_Type::Radius;
    std::string sVarX;          // as typed by the user; empty if not given
    std::string sVarY;
    std::string sX_Title;
    std::string sY_Title;
    bool bX_Axis_Log = false;
    bool bY_Axis_Log = false;
    bool bShow_Y_Extents = false;

    Cut cX_Cut;
    Cut cY_Cut;
    Cut cZ_Cut;
    Cut cR_Cut;

    bool bSVG = false;
    bool bSVG_All = false;
    int iSVG_Num = -1;

    bool bMovie = false;
    unsigned int uiMovie_Num_Min = 0;
    unsigned int uiMovie_Num_Max = std::numeric_limits<unsigned int>::max();
    unsigned int uiMovie_Frame_Delay = 8;   // in 1/100 s, as used by ImageMagick

    bool bDebug = false;

    // Should this checkpoint file number be part of the movie?
    bool Is_Movie_File(int i_iFile_Num) const
    {
        const unsigned int uiFile_Num = static_cast<unsigned int>(i_iFile_Num);
        return bMovie && uiFile_Num >= uiMovie_Num_Min && uiFile_Num <= uiMovie_Num_Max;
    }

    // Should an SVG be kept for this checkpoint file number?
    bool Is_SVG_File(int i_iFile_Num) const
    {
        return bSVG && (bSVG_All || i_iFile_Num == iSVG_Num);
    }

    // Name of the x-axis for use in output filenames.
    std::string X_Name() const
    {
        return sVarX.empty() ? std::string("r") : sVarX;
    }
};

// The range of a cell along one coordinate.
struct Interval
{
    double dMin;
    double dCenter;
    double dMax;
};

// The parts of a cell that are needed for plotting.
struct Cell
{
    Interval cX;        // position along the plot's x-axis
    double dY_Value;    // value of the plot's y-axis variable
};

// Range of the data over all checkpoint files.
struct Data_Limits
{
    double dX_Min = DBL_MAX;
    double dX_Max = -DBL_MAX;
    double dY_Min = DBL_MAX;
    double dY_Max = -DBL_MAX;
    double dTime_Max = -DBL_MAX;

    // Width of a pixel, in x-axis units.
    double X_Pixel_Size() const
    {
        return (dX_Max - dX_Min) / PLOT_WIDTH_PIXELS;
    }
};

// Accumulates the y values of all cells that share a horizontal pixel.
class Y_Subsample
{
public:
    double dMin = std::numeric_limits<double>::max();
    double dMax = std::numeric_limits<double>::lowest();

    void Add(double i_dValue)
    {
        dMin = std::min(dMin, i_dValue);
        dMax = std::max(dMax, i_dValue);
        m_dSum += i_dValue;
        m_nCount++;
    }

    double Get_Average() const
    {
        return (m_nCount > 0) ? m_dSum / m_nCount : 0.0;
    }

private:
    double m_dSum = 0.0;
    size_t m_nCount = 0;
};

typedef std::map<int, std::string> File_Map;        // file number -> filename
typedef std::map<int, Y_Subsample> Sample_Map;      // pixel -> samples
typedef std::map<double, std::string> Plot_Map;     // simulation time -> SVG path


// ----------------------------------------------------------------------------
// Command line
// ----------------------------------------------------------------------------

static void Print_Usage(const char * i_lpszProgram)
{
    fprintf(stderr, "Usage: %s --prefix <prefix> --y-axis <var> [options]\n", i_lpszProgram);
    fprintf(stderr,
        "\tWill read all <prefix>_hdf5_chk_* checkpoint files and extract the time,\n"
        "\tposition (or <x-variable>), and <y-variable1> data.\n");
    fprintf(stderr, "SVG(s) with plots of the data will be generated from the file(s).\n");
    fprintf(stderr, "A movie can be made as well.\n");
    fprintf(stderr, "\t--prefix=<prefix>: the prefix of the checkpoint files no-default (required parameter).\n");
    fprintf(stderr, "\t--x-axis=<var>: The variable to use for the x-axis. To use spatial coordinates, specify r, x, y, or z. Default is r (radius)\n");
    fprintf(stderr, "\t--y-axis=<var>: The variable to use for the y-axis; no-default (required parameter).\n");
    fprintf(stderr, "\t--movie: generate a movie.\n");
    fprintf(stderr, "\t--movie-start=<num>: # of checkpoint file to start the movie at; default 0.\n");
    fprintf(stderr, "\t--movie-end=<num>: # of checkpoint file to end the movie at; default largest #.\n");
    fprintf(stderr, "\t--svg: generate an svg.\n");
    fprintf(stderr, "\t--svg-num=<num>: number of checkpoint file for which to generate an SVG.\n");
    fprintf(stderr, "\t--svg-all: Generate SVG for all checkpoint files.\n");
}

static X_Axis_Type Parse_X_Axis_Type(const std::string & i_sName)
{
    if (i_sName == "x")
        return X_Axis_Type::X;
    if (i_sName == "y")
        return X_Axis_Type::Y;
    if (i_sName == "z")
        return X_Axis_Type::Z;
    if (i_sName == "r")
        return X_Axis_Type::Radius;
    return X_Axis_Type::Variable;
}

static std::string Default_X_Title(const Plot_Options & i_cOptions)
{
    switch (i_cOptions.eX_Axis)
    {
    case X_Axis_Type::X:
        return "x-position [cm]";
    case X_Axis_Type::Y:
        return "y-position [cm]";
    case X_Axis_Type::Z:
        return "z-position [cm]";
    case X_Axis_Type::Radius:
        return "Radius [cm]";
    case X_Axis_Type::Variable:
    default:
        return i_cOptions.sVarX;
    }
}

// Reads the command line into o_cOptions. Returns 0, or an exit code if the
// options are not usable. If several things are wrong all of them are reported,
// and the code for the last one is returned.
static int Read_Options(int i_iArg_Count, const char * i_lpszArg_Values[], Plot_Options & o_cOptions)
{
    int iError = 0;

    xstdlib::command_line_parse cCLO;
    cCLO.Add_Allowed_Option("--x-axis", xstdlib::string,"");
    cCLO.Add_Allowed_Option("--x-axis-log", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--y-axis", xstdlib::string,"");
    cCLO.Add_Allowed_Option("--y-axis-log", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--x-axis-title", xstdlib::string,"");
    cCLO.Add_Allowed_Option("--y-axis-title", xstdlib::string,"");
    cCLO.Add_Allowed_Option("--prefix", xstdlib::string,"");
    cCLO.Add_Allowed_Option("-p", xstdlib::string,"");
    cCLO.Add_Allowed_Option("--svg", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--svg-num", xstdlib::integer,"");
    cCLO.Add_Allowed_Option("--svg-all", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--movie", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--movie-start", xstdlib::integer,"");
    cCLO.Add_Allowed_Option("--movie-end", xstdlib::integer,"");
    cCLO.Add_Allowed_Option("--debug", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--show-extents", xstdlib::empty,"");
    cCLO.Add_Allowed_Option("--x-cut", xstdlib::floating_point,"");
    cCLO.Add_Allowed_Option("--y-cut", xstdlib::floating_point,"");
    cCLO.Add_Allowed_Option("--z-cut", xstdlib::floating_point,"");
    cCLO.Add_Allowed_Option("--r-cut", xstdlib::floating_point,"");
    cCLO.Add_Allowed_Option("--movie-frame-delay", xstdlib::integer,"");

    cCLO.Read_Command_Line(i_iArg_Count, i_lpszArg_Values);

    o_cOptions.bDebug = cCLO.Key_Exists("--debug");
    o_cOptions.bShow_Y_Extents = cCLO.Key_Exists("--show-extents");
    o_cOptions.bX_Axis_Log = cCLO.Key_Exists("--x-axis-log");
    o_cOptions.bY_Axis_Log = cCLO.Key_Exists("--y-axis-log");

    // Cuts
    o_cOptions.cX_Cut.Read_Option(cCLO, "--x-cut");
    o_cOptions.cY_Cut.Read_Option(cCLO, "--y-cut");
    o_cOptions.cZ_Cut.Read_Option(cCLO, "--z-cut");
    o_cOptions.cR_Cut.Read_Option(cCLO, "--r-cut");

    const int iNum_Cuts = o_cOptions.cX_Cut.bSelected + o_cOptions.cY_Cut.bSelected
                        + o_cOptions.cZ_Cut.bSelected + o_cOptions.cR_Cut.bSelected;
    if (iNum_Cuts > 2)
    {
        std::cerr << "More than two cuts have been selected (--x-cut, --y-cut, etc.) - this will only select data from a single cell. Reduce the number of cuts." << std::endl;
        iError = 5;
    }

    // Axes
    if (cCLO.Key_Exists("--x-axis"))
    {
        o_cOptions.sVarX = cCLO.Get_Key_Value_String("--x-axis");
        o_cOptions.eX_Axis = Parse_X_Axis_Type(o_cOptions.sVarX);
    }

    if (cCLO.Key_Exists("--x-axis-title"))
        o_cOptions.sX_Title = cCLO.Get_Key_Value_String("--x-axis-title");
    else
        o_cOptions.sX_Title = Default_X_Title(o_cOptions);

    if (cCLO.Key_Exists("--y-axis"))
        o_cOptions.sVarY = cCLO.Get_Key_Value_String("--y-axis");
    else
    {
        iError = 1;
        fprintf(stderr, "No y-axis specified\n");
    }

    if (cCLO.Key_Exists("--y-axis-title"))
        o_cOptions.sY_Title = cCLO.Get_Key_Value_String("--y-axis-title");
    else
        o_cOptions.sY_Title = o_cOptions.sVarY;

    // Input files
    if (cCLO.Key_Exists("--prefix"))
        o_cOptions.sPrefix = cCLO.Get_Key_Value_String("--prefix");
    else if (cCLO.Key_Exists("-p"))
        o_cOptions.sPrefix = cCLO.Get_Key_Value_String("-p");
    else
    {
        iError = 2;
        fprintf(stderr, "File prefix not specified\n");
    }

    // SVG output
    o_cOptions.bSVG = cCLO.Key_Exists("--svg");
    if (o_cOptions.bSVG)
    {
        const bool bHas_Num = cCLO.Key_Exists("--svg-num");
        o_cOptions.bSVG_All = cCLO.Key_Exists("--svg-all");

        if (o_cOptions.bSVG_All)
        {
            if (bHas_Num)
                fprintf(stdout, "SVG all requested, but a number was also specified; generating all SVG\n");
        }
        else if (bHas_Num)
            o_cOptions.iSVG_Num = cCLO.Get_Key_Value_UInt("--svg-num");
        else
        {
            iError = 3;
            fprintf(stderr, "SVG requested but file number not specified\n");
        }
    }

    // Movie output
    o_cOptions.bMovie = cCLO.Key_Exists("--movie");
    if (o_cOptions.bMovie)
    {
        if (cCLO.Key_Exists("--movie-start"))
            o_cOptions.uiMovie_Num_Min = cCLO.Get_Key_Value_UInt("--movie-start");
        if (cCLO.Key_Exists("--movie-end"))
            o_cOptions.uiMovie_Num_Max = cCLO.Get_Key_Value_UInt("--movie-end");
        if (cCLO.Key_Exists("--movie-frame-delay"))
            o_cOptions.uiMovie_Frame_Delay = cCLO.Get_Key_Value_UInt("--movie-frame-delay");
    }

    return iError;
}


// ----------------------------------------------------------------------------
// Reading checkpoint files
// ----------------------------------------------------------------------------

// Extracts the file number from a checkpoint filename.
static int Get_File_Number(const std::string & i_sFilename, const std::string & i_sPrefix)
{
    const size_t nNum_Pos = i_sPrefix.size() + 10;
    if (nNum_Pos >= i_sFilename.size())
        return 0;
    return std::atoi(i_sFilename.c_str() + nNum_Pos);
}

// Finds the checkpoint files in the current directory that are needed for the
// requested plots and movie.
static File_Map Find_Checkpoint_Files(const Plot_Options & i_cOptions)
{
    File_Map mapFiles;
    const std::string sPattern = i_cOptions.sPrefix + CHECKPOINT_TAG;

    std::error_code ec; // an unreadable directory is treated as an empty one
    for (const fs::directory_entry & cEntry : fs::directory_iterator(".", ec))
    {
        const std::string sName = cEntry.path().filename().string();
        const auto Contains = [&sName](const std::string & i_sText)
        {
            return sName.find(i_sText) != std::string::npos;
        };

        // Skip output that was generated from a checkpoint file, as its name
        // starts with the name of that file.
        // NOTE: the pattern may match anywhere in the name, so a prefix of "run"
        // also finds "test_run_hdf5_chk_0001", and misreads its number.
        if (!Contains(sPattern) || Contains("svg") || Contains("csv") || Contains("mp4"))
            continue;

        const int iFile_Num = Get_File_Number(sName, i_cOptions.sPrefix);
        if (i_cOptions.Is_Movie_File(iFile_Num) || i_cOptions.Is_SVG_File(iFile_Num))
            mapFiles[iFile_Num] = sName;
    }
    return mapFiles;
}

// Returns the index of a variable, or m_uiNum_Vars if the file does not have it.
// Names in the file may be padded with spaces, which are ignored.
static unsigned int Find_Variable_Idx(const XFLASH_File & i_cFile, const std::string & i_sName)
{
    const size_t nLen = i_sName.size();
    unsigned int uiIdx = 0;
    for (; uiIdx < i_cFile.m_uiNum_Vars; uiIdx++)
    {
        const char * lpszName = i_cFile.m_lpszVar_Names[uiIdx];
        if (strncmp(lpszName, i_sName.c_str(), nLen) == 0 &&
            (lpszName[nLen] == ' ' || lpszName[nLen] == 0))
            break;
    }
    return uiIdx;
}

// Looks up the variables to be plotted. o_uiX_Idx is set to NO_VARIABLE if the
// x-axis is a spatial coordinate. Returns false, after printing a message, if a
// variable is not in the file.
static bool Find_Plot_Variables(const XFLASH_File & i_cFile, const std::string & i_sFilename,
                                const Plot_Options & i_cOptions,
                                unsigned int & o_uiX_Idx, unsigned int & o_uiY_Idx)
{
    o_uiX_Idx = NO_VARIABLE;
    if (i_cOptions.eX_Axis == X_Axis_Type::Variable)
    {
        o_uiX_Idx = Find_Variable_Idx(i_cFile, i_cOptions.sVarX);
        if (o_uiX_Idx >= i_cFile.m_uiNum_Vars)
        {
            fprintf(stderr, "Could not find variable %s in %s\n", i_cOptions.sVarX.c_str(), i_sFilename.c_str());
            return false;
        }
    }

    o_uiY_Idx = Find_Variable_Idx(i_cFile, i_cOptions.sVarY);
    if (o_uiY_Idx >= i_cFile.m_uiNum_Vars)
    {
        fprintf(stderr, "Could not find variable %s in %s\n", i_cOptions.sVarY.c_str(), i_sFilename.c_str());
        return false;
    }
    return true;
}

// Returns the range covered by a cell, given the lower edge of its block, the
// width of a cell, and the cell's index within the block.
static Interval Get_Cell_Interval(double i_dBlock_Lower, double i_dWidth, unsigned int i_uiIdx)
{
    const double dLeft = i_dWidth * i_uiIdx + i_dBlock_Lower;
    const double dRight = i_dWidth * (i_uiIdx + 1) + i_dBlock_Lower;

    Interval cResult;
    cResult.dMin = std::min(dLeft, dRight);
    cResult.dCenter = i_dWidth * (i_uiIdx + 0.5) + i_dBlock_Lower;
    cResult.dMax = std::max(dLeft, dRight);
    return cResult;
}

static double Magnitude(double i_dX, double i_dY, double i_dZ)
{
    return std::sqrt(i_dX * i_dX + i_dY * i_dY + i_dZ * i_dZ);
}

// True for ordinary numbers and zero; false for NaN, infinity, and denormals.
static bool Is_Valid(double i_dValue)
{
    return std::isnormal(i_dValue) || i_dValue == 0.0;
}

// Calls i_fnVisit(const Cell &) for every cell that passes the cuts.
//
// FLASH stores its adaptive mesh as a tree of blocks, each holding a small grid
// of cells. Only the leaf blocks (those that have not been refined further) hold
// the finest data for their region, so all other blocks are skipped.
//
// i_lpszDebug_Label starts the line that is printed per block with --debug.
template <typename Visitor>
static void For_Each_Selected_Cell(XFLASH_File & i_cFile, const std::string & i_sFilename,
                                   const Plot_Options & i_cOptions,
                                   unsigned int i_uiX_Idx, unsigned int i_uiY_Idx,
                                   const char * i_lpszDebug_Label, Visitor i_fnVisit)
{
    // Number of cells along each side of a block; the same for all blocks.
    const unsigned int uiNum_X = i_cFile.m_uiBlock_Dimensions[0];
    const unsigned int uiNum_Y = i_cFile.m_uiBlock_Dimensions[1];
    const unsigned int uiNum_Z = i_cFile.m_uiBlock_Dimensions[2];

    for (unsigned int uiBlock = 0; uiBlock < i_cFile.m_uiNum_Blocks; uiBlock++)
    {
        if (i_cOptions.bDebug)
            printf("%s %u, dimensions %u,%u,%u\n", i_lpszDebug_Label, uiBlock, uiNum_X, uiNum_Y, uiNum_Z);

        if (i_cFile.m_lpeBlock_Node_Type[uiBlock] != FR_LEAF_NODE)
            continue;

        // The bounding box array holds a (lower, upper) pair per dimension per
        // block.
        const unsigned int uiOffset = 2 * i_cFile.m_uiNum_Dimensions * uiBlock;
        const auto * lpdBox = i_cFile.m_lpdBlock_Bounding_Box + uiOffset;

        // Size of a single cell, and the length of its diagonal
        const double ddx = (lpdBox[1] - lpdBox[0]) / (double)uiNum_X;
        const double ddy = i_cFile.m_uiNum_Dimensions >= 2 ? (lpdBox[3] - lpdBox[2]) / (double)uiNum_Y : 0;
        const double ddz = i_cFile.m_uiNum_Dimensions >= 3 ? (lpdBox[5] - lpdBox[4]) / (double)uiNum_Z : 0;
        const double ddr = Magnitude(ddx, ddy, ddz);

        XFLASH_Block * lpcX_Block = nullptr;    // only used if x is a variable
        if (i_uiX_Idx != NO_VARIABLE)
            lpcX_Block = i_cFile.GetBlock(i_uiX_Idx, uiBlock);
        XFLASH_Block * lpcY_Block = i_cFile.GetBlock(i_uiY_Idx, uiBlock);

        for (unsigned int uiX = 0; uiX < uiNum_X; uiX++)
        {
            const Interval cX = Get_Cell_Interval(lpdBox[0], ddx, uiX);
            for (unsigned int uiY = 0; uiY < uiNum_Y; uiY++)
            {
                const Interval cY = Get_Cell_Interval(lpdBox[2], ddy, uiY);
                for (unsigned int uiZ = 0; uiZ < uiNum_Z; uiZ++)
                {
                    const Interval cZ = Get_Cell_Interval(lpdBox[4], ddz, uiZ);

                    // Distance of the cell from the origin.
                    // NOTE: the limits assume that coordinates are not negative;
                    // for negative ones the lower corner is the farther one.
                    Interval cR;
                    cR.dMin = Magnitude(cX.dMin, cY.dMin, cZ.dMin);
                    cR.dCenter = Magnitude(cX.dCenter, cY.dCenter, cZ.dCenter);
                    cR.dMax = Magnitude(cX.dMax, cY.dMax, cZ.dMax);

                    if (!i_cOptions.cX_Cut.Test(cX.dCenter, ddx) ||
                        !i_cOptions.cY_Cut.Test(cY.dCenter, ddy) ||
                        !i_cOptions.cZ_Cut.Test(cZ.dCenter, ddz) ||
                        !i_cOptions.cR_Cut.Test(cR.dCenter, ddr))
                        continue;

                    // Cell data is stored with x varying fastest, then y, then z.
                    const unsigned int uiCell = uiZ * uiNum_X * uiNum_Y + uiY * uiNum_X + uiX;

                    Cell cCell;
                    cCell.dY_Value = lpcY_Block->m_lpdData[uiCell];
                    switch (i_cOptions.eX_Axis)
                    {
                    case X_Axis_Type::X:
                        cCell.cX = cX;
                        break;
                    case X_Axis_Type::Y:
                        cCell.cX = cY;
                        break;
                    case X_Axis_Type::Z:
                        cCell.cX = cZ;
                        break;
                    case X_Axis_Type::Radius:
                        cCell.cX = cR;
                        break;
                    case X_Axis_Type::Variable:
                        // A variable has a single value throughout the cell
                        cCell.cX.dMin = cCell.cX.dCenter = cCell.cX.dMax = lpcX_Block->m_lpdData[uiCell];
                        break;
                    }

                    // Warn about bad data, but plot it regardless
                    if (!Is_Valid(cCell.cX.dCenter))
                        fprintf(stderr, "invalid x value at %u in %s\n", uiCell, i_sFilename.c_str());
                    if (!Is_Valid(cCell.dY_Value))
                        fprintf(stderr, "invalid y value at %u in %s\n", uiCell, i_sFilename.c_str());

                    i_fnVisit(cCell);
                }
            }
        }

        if (lpcX_Block != nullptr)
            i_cFile.ReleaseBlock(lpcX_Block);
        i_cFile.ReleaseBlock(lpcY_Block);
    }
}


// ----------------------------------------------------------------------------
// Axis limits
// ----------------------------------------------------------------------------

// Finds the range of the data over all files. Returns false if a variable is
// missing from one of the files.
static bool Find_Data_Limits(const File_Map & i_mapFiles, const Plot_Options & i_cOptions,
                             Data_Limits & o_cLimits)
{
    for (const auto & cEntry : i_mapFiles)
    {
        const std::string & sFilename = cEntry.second;

        XFLASH_File cFile;
        cFile.Open(sFilename.c_str());

        unsigned int uiX_Idx, uiY_Idx;
        if (!Find_Plot_Variables(cFile, sFilename, i_cOptions, uiX_Idx, uiY_Idx))
            return false;

        For_Each_Selected_Cell(cFile, sFilename, i_cOptions, uiX_Idx, uiY_Idx, "Preprocess Block",
            [&](const Cell & i_cCell)
            {
                o_cLimits.dX_Min = std::min(o_cLimits.dX_Min, i_cCell.cX.dMin);
                o_cLimits.dX_Max = std::max(o_cLimits.dX_Max, i_cCell.cX.dMax);
                o_cLimits.dY_Min = std::min(o_cLimits.dY_Min, i_cCell.dY_Value);
                o_cLimits.dY_Max = std::max(o_cLimits.dY_Max, i_cCell.dY_Value);
                o_cLimits.dTime_Max = std::max(o_cLimits.dTime_Max, (double)cFile.m_dTime);
            });
    }
    return true;
}

// Widens the limits so that the axes never have zero length, and so that there
// is some space around the data.
static void Pad_Limits(Data_Limits & io_cLimits)
{
    double & dX_Min = io_cLimits.dX_Min;
    double & dX_Max = io_cLimits.dX_Max;
    double & dY_Min = io_cLimits.dY_Min;
    double & dY_Max = io_cLimits.dY_Max;

    if (dX_Min == dX_Max)
    {
        if (dX_Min == 0.0)
        {
            dX_Min = -1.0;
            dX_Max = 1.0;
        }
        else
        {
            dX_Min -= 0.1 * dX_Min;
            dX_Max += 0.1 * dX_Max;
        }
    }

    if (dY_Min == dY_Max)
    {
        if (dY_Min == 0.0)
        {
            dY_Min = -1.0;
            dY_Max = 1.0;
        }
        else
        {
            dY_Min -= 0.1 * dY_Min;
            dY_Max += 0.1 * dY_Max;
        }
    }
    else
    {
        // Add some space above the data, and also below it unless the axis
        // starts at zero.
        const double dY_Delta = dY_Max - dY_Min;
        dY_Max += 0.05 * dY_Delta;
        if (dY_Min != 0.0)
            dY_Min -= 0.05 * dY_Delta;
    }
}


// ----------------------------------------------------------------------------
// Plots
// ----------------------------------------------------------------------------

// Formats the time label. The number of decimals is based on the average time
// between files, so that consecutive plots have distinct labels.
static std::string Format_Time(double i_dTime, double i_dTime_Max, size_t i_nNum_Files)
{
    const double dMagnitude = std::floor(std::log10(i_dTime_Max / i_nNum_Files));

    std::ostringstream szTime;
    szTime.precision(static_cast<int>(-dMagnitude + 0.001 + 2)); // 0.001 guards against rounding down
    szTime.setf(std::ios::fixed, std::ios::floatfield);
    szTime << "t = " << i_dTime << " s";
    return szTime.str();
}

// Adds the data of a checkpoint file to the samples.
static void Sample_File(XFLASH_File & i_cFile, const std::string & i_sFilename,
                        const Plot_Options & i_cOptions, const Data_Limits & i_cLimits,
                        unsigned int i_uiX_Idx, unsigned int i_uiY_Idx, Sample_Map & io_mapSamples)
{
    const double dPixel_Size = i_cLimits.X_Pixel_Size();
    For_Each_Selected_Cell(i_cFile, i_sFilename, i_cOptions, i_uiX_Idx, i_uiY_Idx, "Block",
        [&](const Cell & i_cCell)
        {
            const size_t nPixel = static_cast<size_t>((i_cCell.cX.dCenter - i_cLimits.dX_Min) / dPixel_Size);
            io_mapSamples[nPixel].Add(i_cCell.dY_Value);
        });
}

// Writes an SVG of the samples to i_sPlot_Path.
static void Write_Plot(const std::string & i_sPlot_Path, const std::string & i_sTime,
                       const Plot_Options & i_cOptions, const Data_Limits & i_cLimits,
                       const Sample_Map & i_mapSamples)
{
    const double dPixel_Size = i_cLimits.X_Pixel_Size();

    // Convert the samples to curves
    std::vector<svgplot::svg_pair> vAverage;
    std::vector<svgplot::svg_pair> vMax;
    std::vector<svgplot::svg_pair> vMin;
    for (const auto & cSample : i_mapSamples)
    {
        const double dX = dPixel_Size * cSample.first + i_cLimits.dX_Min;
        vAverage.push_back(svgplot::svg_pair(dX, cSample.second.Get_Average()));
        vMax.push_back(svgplot::svg_pair(dX, cSample.second.dMax));
        vMin.push_back(svgplot::svg_pair(dX, cSample.second.dMin));
    }

    svgplot::data cPlot;
    cPlot.Set_Plot_Filename(i_sPlot_Path.c_str());

    // Axes
    svgplot::axis_parameters cX_Axis;
    cX_Axis.Set_Title(i_cOptions.sX_Title.c_str());
    cX_Axis.m_bLog = i_cOptions.bX_Axis_Log;
    cX_Axis.m_dLower_Limit = i_cLimits.dX_Min;
    cX_Axis.m_dUpper_Limit = i_cLimits.dX_Max;
    const unsigned int uiX_Axis = cPlot.Set_X_Axis_Parameters(cX_Axis);

    svgplot::axis_parameters cY_Axis;
    cY_Axis.Set_Title(i_cOptions.sY_Title.c_str());
    cY_Axis.m_bLog = i_cOptions.bY_Axis_Log;
    cY_Axis.m_dLower_Limit = i_cLimits.dY_Min;
    cY_Axis.m_dUpper_Limit = i_cLimits.dY_Max;
    const unsigned int uiY_Axis = cPlot.Set_Y_Axis_Parameters(cY_Axis);

    // Curves
    svgplot::line_parameters cLine_Average;
    cPlot.Set_Plot_Data(vAverage, cLine_Average, uiX_Axis, uiY_Axis);
    if (i_cOptions.bShow_Y_Extents)
    {
        svgplot::line_parameters cLine_Min;
        svgplot::line_parameters cLine_Max;
        cLine_Min.m_eColor = svgplot::BLUE;
        cLine_Max.m_eColor = svgplot::RED;
        cPlot.Set_Plot_Data(vMin, cLine_Min, uiX_Axis, uiY_Axis);
        cPlot.Set_Plot_Data(vMax, cLine_Max, uiX_Axis, uiY_Axis);
    }

    // Time label, placed so that it ends at the right edge of the plot
    svgplot::text_parameters cText_Parameters;
    cText_Parameters.m_iFont_Size = 16;
    const double dLabel_Width = i_sTime.size() * LABEL_CHAR_WIDTH_PIXELS * dPixel_Size;
    cPlot.Set_Text_Data(i_cLimits.dX_Max - dLabel_Width, 0.1 * i_cLimits.dY_Max, i_sTime.c_str(),
                        cLine_Average, cText_Parameters, uiX_Axis, uiY_Axis);

    // A single plot on a landscape letter-size page
    svgplot::page_parameters cPage;
    cPage.m_uiNum_Columns = 1;
    cPage.m_uiNum_Rows = 1;
    cPage.m_dWidth_Inches = 11.0;
    cPage.m_dHeight_Inches = 8.5;
    cPlot.Plot(cPage);
}

// Returns the system's directory for temporary files.
static std::string Get_Temp_Path()
{
    std::error_code ec;
    const fs::path cTemp_Dir = fs::temp_directory_path(ec);
    return ec ? std::string("/tmp") : cTemp_Dir.string();
}

// Chooses where to write a plot. SVGs that the user asked for go to the current
// directory; those that are only needed as movie frames are temporary files.
static std::string Get_Plot_Path(int i_iFile_Num, const std::string & i_sFilename,
                                 const Plot_Options & i_cOptions, const std::string & i_sTemp_Path,
                                 size_t i_nFrame)
{
    if (i_cOptions.Is_SVG_File(i_iFile_Num))
        return "./" + i_sFilename + "_" + i_cOptions.X_Name() + "_" + i_cOptions.sVarY + ".svg";

    char lpszFrame[32];
    snprintf(lpszFrame, sizeof(lpszFrame), "%06zu", i_nFrame);
    return i_sTemp_Path + "/" + lpszFrame + ".svg";
}

// Plots every file. Returns the paths of the SVGs, ordered by simulation time.
static Plot_Map Plot_Files(const File_Map & i_mapFiles, const Plot_Options & i_cOptions,
                           const Data_Limits & i_cLimits, const std::string & i_sTemp_Path)
{
    Plot_Map mapPlots;

    for (const auto & cEntry : i_mapFiles)
    {
        Sample_Map mapSamples;

        const int iFile_Num = cEntry.first;
        const std::string & sFilename = cEntry.second;

        XFLASH_File cFile;
        cFile.Open(sFilename.c_str());
        printf("Opened file %s. Time for file is %.1f s\n", sFilename.c_str(), cFile.m_dTime);

        if (i_cOptions.bDebug)
        {
            printf("Finding x: %s\n", i_cOptions.X_Name().c_str());
            printf("Finding y: %s\n", i_cOptions.sVarY.c_str());
        }
        unsigned int uiX_Idx, uiY_Idx;
        if (!Find_Plot_Variables(cFile, sFilename, i_cOptions, uiX_Idx, uiY_Idx))
            continue; // cannot happen: Find_Data_Limits has already checked this

        Sample_File(cFile, sFilename, i_cOptions, i_cLimits, uiX_Idx, uiY_Idx, mapSamples);

        if (i_cOptions.bDebug)
            printf("limits (x, y): %f %f %f %f\n", i_cLimits.dX_Min, i_cLimits.dX_Max, i_cLimits.dY_Min, i_cLimits.dY_Max);

        const std::string sPlot_Path = Get_Plot_Path(iFile_Num, sFilename, i_cOptions, i_sTemp_Path, mapPlots.size());
        const std::string sTime = Format_Time(cFile.m_dTime, i_cLimits.dTime_Max, i_mapFiles.size());
        Write_Plot(sPlot_Path, sTime, i_cOptions, i_cLimits, mapSamples);

        mapPlots.insert(std::make_pair((double)cFile.m_dTime, sPlot_Path));
    }
    return mapPlots;
}


// ----------------------------------------------------------------------------
// Movie
// ----------------------------------------------------------------------------

// Combines the plots into an MP4 named after the range of files it covers.
static void Generate_Movie(const Plot_Map & i_mapPlots, const File_Map & i_mapFiles,
                           const Plot_Options & i_cOptions)
{
    // First and last file number in the movie
    unsigned int uiFirst = std::numeric_limits<unsigned int>::max();
    unsigned int uiLast = 0;
    for (const auto & cEntry : i_mapFiles)
    {
        if (i_cOptions.Is_Movie_File(cEntry.first))
        {
            uiFirst = std::min(uiFirst, (unsigned int)cEntry.first);
            uiLast = std::max(uiLast, (unsigned int)cEntry.first);
        }
    }

    std::ostringstream szOutput_Path;
    szOutput_Path << i_cOptions.sPrefix << CHECKPOINT_TAG << "_" << i_cOptions.X_Name() << "_" << i_cOptions.sVarY
                  << "_" << uiFirst << "_" << uiLast << ".mp4";

    // NOTE: filenames are passed to the shell unquoted, so a prefix or variable
    // name that contains spaces or shell characters will not work.
    std::ostringstream szCommand;
    szCommand << "magick -delay " << i_cOptions.uiMovie_Frame_Delay;
    for (const auto & cPlot : i_mapPlots)
        szCommand << " " << cPlot.second;
    szCommand << " " << szOutput_Path.str();

    printf("Generating movie.\n");
    fflush(stdout); // keep our output ahead of any output from magick
    // NOTE: the result is not checked, so success is reported even if magick fails.
    system(szCommand.str().c_str());
    printf("Movie output as %s\n", szOutput_Path.str().c_str());
}

// Deletes the plots that were written to the temporary directory.
static void Delete_Temp_Plots(const Plot_Map & i_mapPlots, const std::string & i_sTemp_Path)
{
    for (const auto & cPlot : i_mapPlots)
    {
        if (cPlot.second.find(i_sTemp_Path) == std::string::npos)
            continue; // an SVG that the user asked for

        std::error_code ec;
        if (!fs::remove(cPlot.second, ec))
        {
            if (ec)
                std::cerr << "Error deleting file: " << ec.message() << '\n';
            else
                std::cout << "File did not exist.\n";
        }
    }
}


// ----------------------------------------------------------------------------

int main(int i_iArg_Count, const char * i_lpszArg_Values[])
{
    Plot_Options cOptions;
    const int iOption_Error = Read_Options(i_iArg_Count, i_lpszArg_Values, cOptions);
    if (iOption_Error != 0)
    {
        Print_Usage(i_lpszArg_Values[0]);
        return iOption_Error;
    }

    printf("filename %s%s\n", cOptions.sPrefix.c_str(), CHECKPOINT_TAG);
    const File_Map mapFiles = Find_Checkpoint_Files(cOptions);

    // First pass: find axis limits that suit all files
    Data_Limits cLimits;
    if (!Find_Data_Limits(mapFiles, cOptions, cLimits))
        return 6;
    Pad_Limits(cLimits);

    // Second pass: plot each file
    const std::string sTemp_Path = Get_Temp_Path();
    const Plot_Map mapPlots = Plot_Files(mapFiles, cOptions, cLimits, sTemp_Path);

    if (cOptions.bMovie)
    {
        if (mapPlots.size() <= 1)
        {
            std::cerr << "Did not generate movie: one or zero checkpoint files. Try --svg --svg-all instead." << std::endl;
            return 4;
        }
        Generate_Movie(mapPlots, mapFiles, cOptions);
        Delete_Temp_Plots(mapPlots, sTemp_Path);
    }

    return 0;
}
