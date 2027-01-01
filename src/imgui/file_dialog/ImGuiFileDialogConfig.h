#pragma once

// The settings of ImGuiFileDialog 0.6.8 (https://github.com/aiekick/ImGuiFileDialog). Its other files aren't changed

#define USE_STD_FILESYSTEM  // Without it, new folders are created with a shell command

// Ctrl+A would select all files, also while typing. We only want one
#define SelectAllFilesKey ImGuiKey_F24

#define createDirButtonString "New folder"
#define buttonCreateDirString "Create a folder here"
#define resetButtonString "Clear"
#define searchString "Search"
#define okButtonString "OK"
#define cancelButtonString "Cancel"

#define dirEntryString ""
#define linkEntryString ""
#define fileEntryString ""

#define tableHeaderFileNameString "Name"
#define tableHeaderFileSizeString "Size"
#define tableHeaderFileDateTimeString "Date"
#define DateTimeFormat "%Y-%m-%d %H:%M"
#define fileSizeBytes "B"
#define fileSizeKiloBytes "KB"
#define fileSizeMegaBytes "MB"
#define fileSizeGigaBytes "GB"
