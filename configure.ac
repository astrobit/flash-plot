# Release version
m4_define([package_version_major], [1])
m4_define([package_version_minor], [0])
m4_define([package_version_micro], [0])

# API version
m4_define([api_version], [package_version_major])

AC_PREREQ([2.69])
AC_INIT([flash-plot],
        [package_version_major.package_version_minor.package_version_micro],
        [astrobit2@yahoo.com],
        [flash-plot],
        [https://github.com/astrobit/flash-plot])

AM_INIT_AUTOMAKE([foreign subdir-objects])

# Compilers and language
AC_PROG_CXX
AC_LANG([C++])
AX_CXX_COMPILE_STDCXX([20], [noext], [mandatory]) # C++20 is required
AC_OPENMP # xmath requires OpenMP

# Build tools
AC_PROG_MKDIR_P
PKG_PROG_PKG_CONFIG
PKG_INSTALLDIR

PKG_CHECK_MODULES([xflash],[xflash-1],[],[AC_MSG_ERROR([" Could not find xstdlib development package (available at http://github.com/astrobit/xlibs)"])])
PKG_CHECK_MODULES([xstdlib],[xstdlib-1],[],[AC_MSG_ERROR([" Could not find xstdlib development package (available at http://github.com/astrobit/xlibs)"])])
PKG_CHECK_MODULES([xio],[xio-1],[],[AC_MSG_ERROR([" Could not find xstdlib development package (available at http://github.com/astrobit/xlibs)"])])
PKG_CHECK_MODULES([svgplot_cpp],[svgplot-cpp-1],[],[AC_MSG_ERROR([" Could not find svgplot development package (available at http://github.com/astrobit/svgplot-cpp)"])])
#PKG_CHECK_MODULES([HDF5], [hdf5 >= 1.10], [], [AC_MSG_ERROR([HDF5 library not found])])
AX_LIB_HDF5([serial])

# TODO - need to add other header file checks

AC_SUBST([PACKAGE_VERSION_MAJOR], [package_version_major])
AC_SUBST([PACKAGE_VERSION_MINOR], [package_version_minor])
AC_SUBST([PACKAGE_VERSION_MICRO], [package_version_micro])
AC_SUBST([API_VERSION], [api_version])

AC_CONFIG_FILES([
  Makefile
])


AC_OUTPUT
