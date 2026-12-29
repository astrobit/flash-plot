#include <cstdio>
#include <cstdlib>
#include <xflash.h>
#include <dirent.h>
#include <string>
#include <vector>
#include <cfloat>
#include <utility>
#include <cstring>
#include <map>
#include <sstream>
#include <svg_plot.h>
#include <limits>
#include <xstdlib.h>
#include <filesystem>
#include <iostream>

namespace fs = std::filesystem;

unsigned int  Find_Variable_Idx(const XFLASH_File & cFile, const char * i_lpszVar_Name)
{
	unsigned int uiVariable_Idx = 0;
	unsigned int uiLen = strlen(i_lpszVar_Name);

	while (uiVariable_Idx < cFile.m_uiNum_Vars && (strncmp(cFile.m_lpszVar_Names[uiVariable_Idx],i_lpszVar_Name,uiLen) != 0 || (strncmp(cFile.m_lpszVar_Names[uiVariable_Idx],i_lpszVar_Name,uiLen) == 0 && cFile.m_lpszVar_Names[uiVariable_Idx][uiLen] != ' ' && cFile.m_lpszVar_Names[uiVariable_Idx][uiLen] != 0)))
	{
//		printf("%s:%s\n",cFile.m_lpszVar_Names[uiVariable_Idx],i_lpszVar_Name);
		uiVariable_Idx++;
	}
	
	return uiVariable_Idx;
}

int main(int i_iArg_Count, const char * i_lpszArg_Values[])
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
    cCLO.Read_Command_Line(i_iArg_Count,i_lpszArg_Values);
    bool bMovie = false;
    bool bSVG = false;
    int iSVG_Num = -1;
    bool bSVG_All = false;
    bool bX_Axis_Log = false;
    bool bY_Axis_Log = false;
    bool bDebug = cCLO.Key_Exists("--debug");
    
    unsigned int iMovie_Num_Min = 0;
    unsigned int iMovie_Num_Max = std::numeric_limits<unsigned int>::max();
    std::string sFileTitle;
    std::string sVarX;
    std::string sVarY;
    std::string sXTitle;
    std::string sYTitle;
    std::string sTempPath;
    
    unsigned int uiMovie_Frame_Delay = 8;
    
    std::error_code ec;
    fs::path temp_dir = fs::temp_directory_path(ec);
    if (ec) {
        // Handle missing/invalid temp directory
        sTempPath = std::string("/tmp");
    }
    else
    {
        sTempPath = temp_dir;
    }
    bX_Axis_Log = cCLO.Key_Exists("--x-axis-log");
    bY_Axis_Log = cCLO.Key_Exists("--y-axis-log");
    
    if (cCLO.Key_Exists("--x-axis"))
    {
        sVarX = cCLO.Get_Key_Value_String("--x-axis");
    }
    if (cCLO.Key_Exists("--x-axis-title"))
    {
        sXTitle = cCLO.Get_Key_Value_String("--x-axis-title");
    }
    else
    {
        if (sVarX.empty())
            sXTitle = std::string("Radius [cm]");
        else
            sXTitle = sVarX;
    }
    
    if (!cCLO.Key_Exists("--y-axis"))
    {
        iError = 1;
        fprintf(stderr, "No y-axis specified\n");
    }
    else
        sVarY = cCLO.Get_Key_Value_String("--y-axis");
    
    if (cCLO.Key_Exists("--y-axis-title"))
    {
        sYTitle = cCLO.Get_Key_Value_String("--y-axis-title");
    }
    else
        sYTitle = sVarY;

    if (!cCLO.Key_Exists("--prefix") && !cCLO.Key_Exists("-p"))
    {
        iError = 2;
        fprintf(stderr, "File prefix not specified\n");
    }
    else if (cCLO.Key_Exists("--prefix"))
    {
        sFileTitle = cCLO.Get_Key_Value_String("--prefix");
    }
    else
        sFileTitle = cCLO.Get_Key_Value_String("-p");
    
    if (cCLO.Key_Exists("--svg"))
    {
        bSVG = true;
        if (!cCLO.Key_Exists("--svg-num"))
        {
            if (!cCLO.Key_Exists("--svg-all"))
            {
                iError = 3;
                fprintf(stderr, "SVG requested but file number not specified\n");
            }
            else
            {
                bSVG_All = true;
            }
        }
        else
        {
            if (cCLO.Key_Exists("--svg-all"))
            {
                bSVG_All = true;
                fprintf(stdout, "SVG all requested, but a number was also specified; generating all SVG\n");
            }
            else
                iSVG_Num = cCLO.Get_Key_Value_UInt("--svg-num");
        }
    }
//    printf("svg num %i\n",iSVG_Num);
    bMovie = cCLO.Key_Exists("--movie");
    if (bMovie)
    {
        if (cCLO.Key_Exists("--movie-start"))
            iMovie_Num_Min = cCLO.Get_Key_Value_UInt("--movie-start");
        if (cCLO.Key_Exists("--movie-end"))
            iMovie_Num_Max = cCLO.Get_Key_Value_UInt("--movie-end");
        if (cCLO.Key_Exists("--movie-frame-delay"))
            uiMovie_Frame_Delay = cCLO.Get_Key_Value_UInt("--movie-frame-delay");
    }
    
    if (iError != 0)
	{
		fprintf(stderr,"Usage: %s --prefix <prefix> --y-axis <var> [options]\n",i_lpszArg_Values[0]);
		fprintf(stderr,
"\tWill read all <prefix>_hdf5_chk_* checkpoint files and extract the time,\n\tposition (or <x-variable>), and <y-variable1> data.\n");
        fprintf(stderr,"SVG(s) with plots of the data will be generated from the file(s).\n");
        fprintf(stderr,"A movie can be made as well.\n");
        fprintf(stderr,"\t--prefix <prefix>: the prefix of the checkpoint files no-default (required parameter).\n");
        fprintf(stderr,"\t--x-axis <var>: The variable to use for the x-axis; default is x position.\n");
        fprintf(stderr,"\t--y-axis <var>: The variable to use for the y-axis; no-default (required parameter).\n");
        fprintf(stderr,"\t--movie: generate a movie.\n");
        fprintf(stderr,"\t--movie-start <num>: # of checkpoint file to start the movie at; default 0.\n");
        fprintf(stderr,"\t--movie-end <num>: # of checkpoint file to end the movie at; default largest #.\n");
        fprintf(stderr,"\t--svg: generate an svg.\n");
        fprintf(stderr,"\t--svg-num <num>: number of checkpoint file for which to generate an SVG.\n");
        fprintf(stderr,"\t--svg-all: Generate SVG for all checkpoint files.\n");
//		fprintf(stderr,"\tThese will be used to generate a movie showing the evolution of these over time.\n");

	}
	else
	{
//		const char *lpszFileTitle  = i_lpszArg_Values[1];
//		const char *lpszVariable_X  = i_lpszArg_Values[2];
//		const char *lpszVariable_Y  = i_lpszArg_Values[2];
		std::stringstream sFilename;
		sFilename << sFileTitle << "_hdf5_chk";
		printf("filename %s\n",sFilename.str().c_str());
//		char lpszVar_X_Fixed[5];
//		char lpszVar_Y_Fixed[5];
//		strcpy(lpszVar_X_Fixed,lpszVariable_X);
/*		char *  lpCursor = lpszVar_X_Fixed;
		unsigned int uiI = 0;
		while (lpCursor[uiI] != 0)
			uiI++;
		for (; uiI < 4; uiI++)
			lpCursor[uiI] = ' ';
		lpCursor[4] = 0;*/
//		char * lpCursor = lpszVar_Y_Fixed;
//		unsigned int uiI;
//		uiI = 0;
//		while (lpCursor[uiI] != 0)
//			uiI++;
//		for (; uiI < 4; uiI++)
//			lpCursor[uiI] = ' ';
//		lpCursor[4] = 0;

		std::map<int, std::string> mapFiles;
		
		DIR * dirList = opendir (".");
		if (dirList)
		{
			dirent64 * direntInfo = readdir64(dirList);
			while (direntInfo)
			{
//				printf("%s\n",direntInfo->d_name);
				if (strstr(direntInfo->d_name,sFilename.str().c_str()) != nullptr)
				{
				    // preliminary mattch ; make sure this is not an SVG or CSV
            		if (strstr(direntInfo->d_name,"svg") == nullptr && strstr(direntInfo->d_name,"csv") == nullptr && strstr(direntInfo->d_name,"mp4") == nullptr)
            		{
		                int nNum_Pos = sFileTitle.size() + 11;
		                int iFileNum = std::atoi(direntInfo->d_name + nNum_Pos);
		                if (bMovie && (iFileNum >= iMovie_Num_Min && iFileNum <= iMovie_Num_Max) ||
		                    bSVG && (bSVG_All || iFileNum == iSVG_Num))
                		    mapFiles[iFileNum] = direntInfo->d_name;
    				}
			    }
				direntInfo = readdir64(dirList);
			}
		}
		std::map<double,std::string > szPlot_List;
		double dX_min = DBL_MAX;
		double dX_max = -DBL_MAX;
		double	dY_min = DBL_MAX;
		double	dY_max = -DBL_MAX;
		double dT_max = -DBL_MAX;
		// first identify x and y minima and maxima, and time maxima for all data
		for (auto cI = mapFiles.begin(); cI != mapFiles.end(); cI++)
		{
			XFLASH_File	cFlash_File;
			XFLASH_Block * lpcBlock;
//			XFLASH_Block * lpcHydBlock;
//			XFLASH_Block * lpcHe3Block;
			XFLASH_Block * lpcX_Block = nullptr;
			XFLASH_Block * lpcY_Block = nullptr;

//			printf("opening %s\n",(*cI).c_str());
//printf("here\n");
			cFlash_File.Open(cI->second.c_str());
//printf("here again\n");
		
			unsigned int uiX_Idx = sVarX.empty() ? std::numeric_limits<unsigned int>::max() : Find_Variable_Idx(cFlash_File,sVarX.c_str());
//			printf("find\n");
			unsigned int uiY_Idx = Find_Variable_Idx(cFlash_File,sVarY.c_str());
			if (cFlash_File.m_uiNum_Vars <= uiY_Idx)
			{
			    fprintf(stderr, "Could not find variable %s in %s\n",sVarY.c_str(), cI->second.c_str());
			    return 3;
			}
			//printf("%i %i\n",uiX_Idx,uiY_Idx);
//			unsigned int uiHe3_Idx = Find_Variable_Idx(cFlash_File,"he3");
//			unsigned int uiHyd_Idx = Find_Variable_Idx(cFlash_File,"hyd");
//			printf("loop\n");
			for (unsigned int uiJ = 0; uiJ < cFlash_File.m_uiNum_Blocks; uiJ++)
			{
				int iOffset = 2 * cFlash_File.m_uiNum_Dimensions * uiJ;
				double ddx = (cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 1] - cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 0]);
				ddx /= (double)cFlash_File.m_uiBlock_Dimensions[0];

				if (cFlash_File.m_lpeBlock_Node_Type[uiJ] == FR_LEAF_NODE)
				{
//			printf("leaf\n");
//					lpcHydBlock = cFlash_File.GetBlock(uiHyd_Idx,uiJ);
//					lpcHe3Block = cFlash_File.GetBlock(uiHe3_Idx,uiJ);
                    if (!sVarX.empty() && uiX_Idx < cFlash_File.m_uiNum_Vars)
    					lpcX_Block = cFlash_File.GetBlock(uiX_Idx,uiJ);
					lpcY_Block = cFlash_File.GetBlock(uiY_Idx,uiJ);
//					if (lpcY_Block == nullptr)
//					    printf("y fault\n");
					for (unsigned int uiL = 0; uiL < cFlash_File.m_uiBlock_Dimensions[0]; uiL++)
					{
//			printf("block\n");
                        
                        if (lpcX_Block == nullptr)
                        { // use lower and upper bounds of the block for the minimum and maximum
    						double dXl = ddx * (uiL) + cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 0];
    						double dXr = ddx * (uiL + 1) + cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 0];
					        if (dXl < dX_min)
						        dX_min = dXl;
					        if (dXr > dX_max)
						        dX_max = dXr;
                        }
                        else
                        {
    						double dX = lpcX_Block->m_lpdData[uiL];
					        if (dX < dX_min)
						        dX_min = dX;
					        if (dX > dX_max)
						        dX_max = dX;
                        }
					    if (lpcY_Block->m_lpdData[uiL] < dY_min)
						    dY_min = lpcY_Block->m_lpdData[uiL];
					    if (lpcY_Block->m_lpdData[uiL] > dY_max)
						    dY_max = lpcY_Block->m_lpdData[uiL];
						if (cFlash_File.m_dTime > dT_max)
						    dT_max = cFlash_File.m_dTime;
					}
//					cFlash_File.ReleaseBlock(lpcHydBlock);
//					cFlash_File.ReleaseBlock(lpcHe3Block);
                    if (lpcX_Block != nullptr)
           			    cFlash_File.ReleaseBlock(lpcX_Block);
					cFlash_File.ReleaseBlock(lpcY_Block);
				}
			}
		}
//		printf("debug x/y min/max %f %f %f %f\n",dX_min,dX_max,dY_min,dY_max);
		double dTime_Precision = std::floor(std::log10(dT_max / mapFiles.size()));
		double dTime_Max_Precision = std::ceil(std::log10(dT_max));
		
		unsigned int uiMin_File_Process = std::numeric_limits<unsigned int>::max();
		unsigned int uiMax_File_Process = std::numeric_limits<unsigned int>::min();
		
		class y_subsample
		{
		    public:
		    double dMin;
		    double dMax;
		    double dSum;
		    size_t nCount;
		    y_subsample()
		    {
		        dMin = std::numeric_limits<double>::max();
		        dMax = std::numeric_limits<double>::min();
		        dSum = 0.0;
		        nCount = 0;
		    }
		    void Add(double dValue)
		    {
		        if (dValue < dMin)
		            dMin = dValue;
		        if (dValue > dMax)
		            dMax = dValue;
		        dSum += dValue;
		        nCount++;
		    }
		    double Get_Average()
		    {
		        return (nCount > 0) ? dSum / nCount : 0;
		    }
		};
		std::map<int,y_subsample> mapSampling;
		double dX_Point_Size = (dX_max - dX_min) / 547.0; // 547 pixels is the SVG viewing area width
		
		// get the file data and produce a plot for each file
		for (auto cI = mapFiles.begin(); cI != mapFiles.end(); cI++)
		{
		    int nNum_Pos = sFileTitle.size() + 11;
		    int iFileNum = std::atoi(cI->second.c_str() + nNum_Pos);
//		    printf("%s %i\n",cI->c_str(), iFileNum);
		    if ((bMovie && (iFileNum >= iMovie_Num_Min && iFileNum <= iMovie_Num_Max)) || (bSVG && (bSVG_All || iSVG_Num == iFileNum)))
		    {
		        if (bMovie && (iFileNum >= iMovie_Num_Min && iFileNum <= iMovie_Num_Max))
		        {
    		        if (iFileNum < uiMin_File_Process)
    		            uiMin_File_Process = iFileNum;
    		        if (iFileNum > uiMax_File_Process)
    		            uiMax_File_Process = iFileNum;
    		    }
			    XFLASH_File	cFlash_File;
			    XFLASH_Block * lpcBlock;
    //			XFLASH_Block * lpcHydBlock;
    //			XFLASH_Block * lpcHe3Block;
    			XFLASH_Block * lpcX_Block = nullptr;
			    XFLASH_Block * lpcY_Block = nullptr;

			    cFlash_File.Open(cI->second.c_str());
			    printf("Opened file %s. Time for file is %.1f s\n",cI->second.c_str(),cFlash_File.m_dTime);
		        if (bDebug)
			        printf("Finding x: %s\n", sVarX.empty() ? "x" : sVarX.c_str());
    			unsigned int uiX_Idx = sVarX.empty() ? std::numeric_limits<unsigned int>::max() : Find_Variable_Idx(cFlash_File,sVarX.c_str());
		        if (bDebug)
			        printf("Finding y: %s\n", sVarY.c_str());
			    unsigned int uiY_Idx = Find_Variable_Idx(cFlash_File,sVarY.c_str());
			    
    //			unsigned int uiHe3_Idx = Find_Variable_Idx(cFlash_File,"he3");
    //			unsigned int uiHyd_Idx = Find_Variable_Idx(cFlash_File,"hyd");
			    std::vector < svgplot::svg_pair> vData;
			    for (unsigned int uiJ = 0; uiJ < cFlash_File.m_uiNum_Blocks; uiJ++)
			    {
			        if (bDebug)
    			        printf("Block %i, dimensions %i\n", uiJ, cFlash_File.m_uiBlock_Dimensions[0]);
				    int iOffset = 2 * cFlash_File.m_uiNum_Dimensions * uiJ;
				    double ddx = (cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 1] - cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 0]);
				    ddx /= (double)cFlash_File.m_uiBlock_Dimensions[0];

				    if (cFlash_File.m_lpeBlock_Node_Type[uiJ] == FR_LEAF_NODE)
				    {
					    //lpcHydBlock = cFlash_File.GetBlock(uiHyd_Idx,uiJ);
					    //lpcHe3Block = cFlash_File.GetBlock(uiHe3_Idx,uiJ);
                        if (!sVarX.empty() && uiX_Idx < cFlash_File.m_uiNum_Vars)
        					lpcX_Block = cFlash_File.GetBlock(uiX_Idx,uiJ);
					    lpcY_Block = cFlash_File.GetBlock(uiY_Idx,uiJ);
					    for (unsigned int uiL = 0; uiL < cFlash_File.m_uiBlock_Dimensions[0]; uiL++)
					    {
						    double dX = lpcX_Block == nullptr ? ddx * (uiL + 0.5) + cFlash_File.m_lpdBlock_Bounding_Box[iOffset + 0] : lpcX_Block->m_lpdData[uiL];
						    size_t nX_pix = static_cast<std::size_t>((dX - dX_min) / dX_Point_Size);
						    if (!mapSampling.contains(nX_pix))
						    {
    						    mapSampling[nX_pix] = y_subsample();
						    }
						    mapSampling[nX_pix].Add(lpcY_Block->m_lpdData[uiL]);
						    
						    if (!std::isnormal(dX) && dX != 0.0)
						        fprintf(stderr, "invalid x value at %i in %s\n", uiL, cI->second.c_str());
						    if (!std::isnormal(lpcY_Block->m_lpdData[uiL]) && lpcY_Block->m_lpdData[uiL] != 0.0)
						        fprintf(stderr, "invalid y value at %i in %s\n", uiL, cI->second.c_str());
					    }
					    //cFlash_File.ReleaseBlock(lpcHydBlock);
					    //cFlash_File.ReleaseBlock(lpcHe3Block);
    //					cFlash_File.ReleaseBlock(lpcX_Block);
					    cFlash_File.ReleaseBlock(lpcY_Block);
				    }
			    }
			    for (auto cI = mapSampling.begin(); cI != mapSampling.end(); cI++)
			    {
			        double dX = dX_Point_Size * cI->first + dX_min;
        		    vData.push_back(svgplot::svg_pair(dX,cI->second.Get_Average()));
        		}

			    svgplot::data cPlot;
			    svgplot::page_parameters	cPlot_Parameters;
			    char lpszPlotName[128];
			    
			    if (bSVG && (bSVG_All || iSVG_Num == iFileNum))
        			sprintf(lpszPlotName,"./%s_%s_%s.svg",cI->second.c_str(), sVarX.empty() ? "x" : sVarX.c_str(), sVarY.c_str());
                else			
        			sprintf(lpszPlotName,"%s/%06i.svg",sTempPath.c_str(),szPlot_List.size());
			    svgplot::axis_parameters	cX_Axis;
			    svgplot::axis_parameters	cY_Axis;
			    
			    
			    cX_Axis.Set_Title(sXTitle.c_str());
			    if (dX_min == dX_max)
			    {
			        if (dX_min == 0.0)
			        {
			            dX_min = -1.0;
			            dX_max = 1.0;
			        }
			        else
			        {
			            dX_min -= 0.1 * dX_min;
			            dX_max += 0.1 * dX_max;
			        }
			    }
			    cX_Axis.m_dLower_Limit = dX_min;
			    cX_Axis.m_dUpper_Limit = dX_max;
			    cX_Axis.m_bLog = bX_Axis_Log;
			    
			    cY_Axis.Set_Title(sYTitle.c_str());
			    cY_Axis.m_bLog = bY_Axis_Log;
			    if (dY_min == dY_min)
			    {
			        if (dY_min == 0.0)
			        {
			            dY_min = -1.0;
			            dY_max = 1.0;
			        }
			        else
			        {
			            dY_min -= 0.1 * dY_min;
			            dY_min += 0.1 * dY_min;
			        }
			    }
			    cY_Axis.m_dLower_Limit = dY_min;
			    cY_Axis.m_dUpper_Limit = dY_max;
			    std::ostringstream szTime;
			    
			    int iTime_Precision = static_cast<int>(-dTime_Precision + 0.001 + 2);
			    szTime << "t = ";
			    szTime.precision(iTime_Precision);
			    szTime.setf( std::ios::fixed, std:: ios::floatfield ); // floatfield set to fixed
			    szTime << cFlash_File.m_dTime;
			    szTime << " s";
			    
			    double dTime_Size = dTime_Max_Precision - (dTime_Precision > 0 ? 0 : dTime_Precision);
			    
			    svgplot::text_parameters cText_Parameters;
			    cText_Parameters.m_iFont_Size = 16;
    //			printf("%s\n",szTime.str().c_str());

		        if (bDebug)
			        printf("limits (x, y): %f %f %f %f\n", dX_min, dX_max, dY_min, dY_max);

			    szPlot_List.insert(std::pair<double,std::string>(cFlash_File.m_dTime,lpszPlotName));
			    // plot data
			    svgplot::line_parameters 	cLine_Parameters_Ej;
			    svgplot::line_parameters 	cLine_Parameters_Sh;
			    unsigned int uiX_Axis = cPlot.Set_X_Axis_Parameters( cX_Axis);
			    unsigned int uiY_Axis = cPlot.Set_Y_Axis_Parameters( cY_Axis);
			    cPlot.Set_Plot_Filename(lpszPlotName);
			    cPlot_Parameters.m_uiNum_Columns = 1;
			    cPlot_Parameters.m_uiNum_Rows = 1;
			    cPlot_Parameters.m_dWidth_Inches = 11.0;
			    cPlot_Parameters.m_dHeight_Inches = 8.5;
			    unsigned int uiPlot = cPlot.Set_Plot_Data(vData,cLine_Parameters_Ej,uiX_Axis,uiY_Axis);
			    cPlot.Set_Text_Data(0.95 * dX_max - dTime_Size * 0.030 * dX_max, 0.1 * dY_max, szTime.str().c_str(), cLine_Parameters_Ej, cText_Parameters, uiX_Axis, uiY_Axis);
			    cPlot.Plot(cPlot_Parameters);
            }
		}

/*		for (std::map<double,std::string>::iterator cI = szPlot_List.begin(); cI != szPlot_List.end(); cI++)
		{
			std::ostringstream szAnimate_Command;
			szAnimate_Command << "magick convert -background white -flatten ";
			szAnimate_Command << cI->second;
			szAnimate_Command << " ";
			szAnimate_Command << cI->second;
			szAnimate_Command << ".png";
			system(szAnimate_Command.str().c_str());
		}*/
        if (bMovie && szPlot_List.size() > 1)
        {
		    std::ostringstream szAnimate_Command;
		    std::ostringstream szOutput_Path;
		    szAnimate_Command << "magick -delay " << uiMovie_Frame_Delay;
		    for (std::map<double,std::string>::iterator cI = szPlot_List.begin(); cI != szPlot_List.end(); cI++)
		    {
			    szAnimate_Command << " ";
			    szAnimate_Command << cI->second;
		    }
		    szOutput_Path << sFilename.str() << "_" << (sVarX.empty() ? "x" : sVarX) << "_" << sVarY << "_" << uiMin_File_Process << "_" << uiMax_File_Process << ".mp4";
		    szAnimate_Command << " " << szOutput_Path.str();
		    printf("Generating movie.\n");
		    system(szAnimate_Command.str().c_str());
		    printf("Movie output as %s\n",szOutput_Path.str().c_str());
            // delete tmp files		    
		    for (std::map<double,std::string>::iterator cI = szPlot_List.begin(); cI != szPlot_List.end(); cI++)
            {
                if (cI->second.find(sTempPath)	!= std::string::npos)
                {	    
		            fs::path file_path = cI->second;
                    std::error_code ec; // Prevents exceptions on permission errors

                    if (fs::remove(file_path, ec)) {
                        //std::cout << "File deleted successfully.\n";
                    } else if (ec) {
                        std::cerr << "Error deleting file: " << ec.message() << '\n';
                    } else {
                        std::cout << "File did not exist.\n";
                    }
                }
            }

        }
        else if (bMovie && szPlot_List.size() <= 1)
        {
            std::cerr << "Did not generate movie: one or zero checkpoint files. Try --svg --svg-all insetead." << std::endl;
            iError = 4;
        }
/*		for (std::map<double,std::string>::iterator cI = szPlot_List.begin(); cI != szPlot_List.end(); cI++)
		{
			std::ostringstream szRemove_Command;
			std::ostringstream szRemove2_Command;
			szRemove_Command << "rm ";
			szRemove2_Command << "rm ";
			szRemove_Command << cI->second;
			szRemove2_Command << cI->second;
			szRemove2_Command << ".png";
			system(szRemove_Command.str().c_str());
			system(szRemove2_Command.str().c_str());
		}*/
	}

	return iError;
}
