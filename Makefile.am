AUTOMAKE_OPTIONS = foreign subdir-objects
ACLOCAL_AMFLAGS = -I m4

bin_PROGRAMS = flash-plot flash-csv flash-listvars
AM_CPPFLAGS = -I${srcdir}/include ${xflash_CFLAGS} ${hdf5_CFLAGS} ${svgplot_cpp_CFLAGS} ${xstdlib_CFLAGS}

flash_plot_SOURCES = src/flash-plot.cpp
flash_plot_LDADD = ${xflash_LIBS} ${hdf5_LIBS} ${svgplot_cpp_LIBS} ${xstdlib_LIBS}

flash_csv_SOURCES = src/flash-csv.cpp
flash_csv_LDADD = ${xflash_LIBS} ${hdf5_LIBS} ${xstdlib_LIBS}

flash_listvars_SOURCES = src/flash-listvars.cpp
flash_listvars_LDADD = ${xflash_LIBS} ${hdf5_LIBS} ${xstdlib_LIBS}

