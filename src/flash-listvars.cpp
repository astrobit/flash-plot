/*
   flash-listvars

   Lists the names of the variables stored in a FLASH checkpoint file, one per
   line.

   Usage: flash-listvars <hdf5-file>
*/

#include <cstdio>
#include <cstdlib>

#include "xflash.h"

int main(int iArgC, char ** lpszArgV)
{
    if (iArgC <= 1)
    {
        printf("Usage: %s <hdf5-file>\n", lpszArgV[0]);
        printf("Reads <hdf5-file> and displays the variable names in the block\n");
        return 0;
    }

    const char * lpszFilename = lpszArgV[1];
    printf("Opening file %s.\n", lpszFilename);

    XFLASH_File cFile;
    cFile.Open(lpszFilename);

    // A file without any blocks holds no data, so there is nothing to list.
    if (cFile.m_uiNum_Blocks > 0)
    {
        for (unsigned int uiVar = 0; uiVar < cFile.m_uiNum_Vars; uiVar++)
            printf("%s\n", cFile.m_lpszVar_Names[uiVar]);

        cFile.Close();
    }

    return 0;
}
