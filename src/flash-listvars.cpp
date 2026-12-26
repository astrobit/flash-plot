#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <float.h>
#include <unistd.h>
#include <ctype.h>
#include "xflash.h"


/* sfocu(argc, argv)

   Compares two flash checkpoint files, to decide wether or not they have
   the same data. Does not load all the file into memory at once, so should
   be able to deal with large datasets.
*/
int main(int iArgC, char ** lpszArgV)
{
	XFLASH_File	cFile;
	XFLASH_Block ** lpBlocks;
	FILE * fileOut = NULL;
	unsigned int uiI, iVar, i, j, k,  cellIdx;
	unsigned int iLeafBlocks;
	double	ddx = 0.0, ddy = 0.0, ddz = 0.0;
	double x0 = 0.0, y0 = 0.0, z0 = 0.0;

  /* Open files */
    if (iArgC > 1)
    {
	    printf("Opening file %s.\n",lpszArgV[1]);

	    cFile.Open(lpszArgV[1]);
	    
	    if (cFile.m_uiNum_Blocks > 0)
	    {
		        // Variable names
	        for(iVar = 0; iVar < cFile.m_uiNum_Vars; iVar++)
	        {
		        printf("%s\n",cFile.m_lpszVar_Names[iVar]);
	        }

    	    cFile.Close();
        }
	        /* Cleanup */
    }
    else
    {
        printf("Usage: %s <hdf5-file>\n",lpszArgV[0]);
        printf("Reads <hdf5-file> and displays the variable names in the block\n");
    }
	return 0;
}

