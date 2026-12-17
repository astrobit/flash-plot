AUTOMAKE_OPTIONS = foreign subdir-objects
bin_PROGRAMS = flash-plot flash-csv

flash_plot_SOURCES = src/flash-plot.cpp
flash_plot_LDADD = -lxflash -lhdf5 -lsvgplot-cpp -lxstdlib

flash_csv_SOURCES = src/flash-csv.cpp
flash_csv_LDADD = -lxflash -lhdf5 -lxstdlib

