/*
   flash-csv

   Converts a 1-d FLASH checkpoint file to CSV. The output is written next to
   the input as <hdf5-file>.csv, with one row per cell:

       x, y, z, <variable 1>, <variable 2>, ...

   Usage: flash-csv <hdf5-file>

   Background: FLASH stores its adaptive mesh as a tree of blocks, each holding
   a small grid of cells. Only the leaf blocks (those that have not been refined
   further) hold the finest data for their region, so only they are exported.
   Blocks are read one at a time, so the whole file is never held in memory.
*/

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "xflash.h"

// Writes the column titles: the coordinates, then every variable in the file.
static void Write_Header(FILE * fileOut, const XFLASH_File & cFile)
{
    fprintf(fileOut, "x, y, z");
    for (unsigned int uiVar = 0; uiVar < cFile.m_uiNum_Vars; uiVar++)
        fprintf(fileOut, ", %s", cFile.m_lpszVar_Names[uiVar]);
    fprintf(fileOut, "\n");
}

// Writes one row for each cell of the given block.
static void Write_Block(FILE * fileOut, XFLASH_File & cFile, unsigned int uiBlock)
{
    // Load this block's data for every variable; lpBlocks is indexed by variable.
    std::vector<XFLASH_Block *> lpBlocks(cFile.m_uiNum_Vars);
    for (unsigned int uiVar = 0; uiVar < cFile.m_uiNum_Vars; uiVar++)
        lpBlocks[uiVar] = cFile.GetBlock(uiVar, uiBlock);

    // All variables share the same grid, so take the cell counts from the first.
    const unsigned int uiNum_X = lpBlocks[0]->m_uiSize[0];
    const unsigned int uiNum_Y = lpBlocks[0]->m_uiSize[1];
    const unsigned int uiNum_Z = lpBlocks[0]->m_uiSize[2];

    // The bounding box array holds a (lower, upper) pair per dimension per block.
    // Dimensions that are not in the file keep an origin and cell size of 0.
    const unsigned int uiOffset = 2 * cFile.m_uiNum_Dimensions * uiBlock;
    const auto * lpdBox = cFile.m_lpdBlock_Bounding_Box + uiOffset;

    double x0 = 0.0, y0 = 0.0, z0 = 0.0;    // lower corner of the block
    double ddx = 0.0, ddy = 0.0, ddz = 0.0; // size of a single cell

    x0 = lpdBox[0];
    ddx = (lpdBox[1] - lpdBox[0]) / (double)uiNum_X;
    if (cFile.m_uiNum_Dimensions >= 2)
    {
        y0 = lpdBox[2];
        ddy = (lpdBox[3] - lpdBox[2]) / (double)uiNum_Y;
    }
    if (cFile.m_uiNum_Dimensions >= 3)
    {
        z0 = lpdBox[4];
        ddz = (lpdBox[5] - lpdBox[4]) / (double)uiNum_Z;
    }

    // main() only accepts 1-d data, so the y and z loops currently run once.
    for (unsigned int i = 0; i < uiNum_X; i++)
    {
        for (unsigned int j = 0; j < uiNum_Y; j++)
        {
            for (unsigned int k = 0; k < uiNum_Z; k++)
            {
                // Cell data is stored with x varying fastest, then y, then z.
                const unsigned int uiCell = i + j * uiNum_X + k * uiNum_X * uiNum_Y;

                fprintf(fileOut, "%.17e, %.17e, %.17e",
                        (i + 0.5) * ddx + x0,
                        (j * 0.5) * ddy + y0,
                        (k * 0.5) * ddz + z0);

                for (unsigned int uiVar = 0; uiVar < cFile.m_uiNum_Vars; uiVar++)
                    fprintf(fileOut, ", %.17e", lpBlocks[uiVar]->m_lpdData[uiCell]);
                fprintf(fileOut, "\n");
            }
        }
    }

    for (XFLASH_Block * lpBlock : lpBlocks)
        cFile.ReleaseBlock(lpBlock);
}

int main(int iArgC, char ** lpszArgV)
{
    if (iArgC <= 1)
    {
        printf("Usage: %s <hdf5-file>\n", lpszArgV[0]);
        printf("Reads <hdf5-file> and outputs <hdf5-file>.csv with the data in human readable form.\n");
        return 0;
    }

    const std::string sIn_Filename = lpszArgV[1];
    const std::string sOut_Filename = sIn_Filename + ".csv";

    printf("Opening file %s.\n", sIn_Filename.c_str());

    XFLASH_File cFile;
    cFile.Open(sIn_Filename.c_str());

    printf("Found %u blocks in file.\n", (unsigned int)cFile.m_uiNum_Blocks);
    if (cFile.m_uiNum_Blocks == 0)
        return 0;

    // A 1-d dataset has blocks that are only one cell wide in y and z.
    if (cFile.m_uiBlock_Dimensions[1] > 1 || cFile.m_uiBlock_Dimensions[2] > 1)
    {
        printf("Error: dataset is not 1-d.  Exiting.\n");
        return 0; // NOTE: reports success to the shell despite the error
    }

    FILE * fileOut = fopen(sOut_Filename.c_str(), "wt");
    if (fileOut == nullptr)
    {
        fprintf(stderr, "Error: could not open %s for writing.\n", sOut_Filename.c_str());
        cFile.Close();
        return 1;
    }

    Write_Header(fileOut, cFile);

    // Rows appear in the order the blocks are stored in the file.
    for (unsigned int uiBlock = 0; uiBlock < cFile.m_uiNum_Blocks; uiBlock++)
    {
        if (cFile.m_lpeBlock_Node_Type[uiBlock] == FR_LEAF_NODE)
            Write_Block(fileOut, cFile, uiBlock);
    }

    fclose(fileOut);
    cFile.Close();
    return 0;
}
