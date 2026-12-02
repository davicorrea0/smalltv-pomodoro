#pragma once
// Shared configuration for both C (lfs.c/lfs_util.c) and C++ (LittleFS.h/LittleFS.cpp).
// Keeping all layout-affecting defines here prevents struct size mismatches
// (LFS_NAME_MAX affects lfs_info; LFS_MULTIVERSION affects lfs_config).
#define LFS_NAME_MAX 32
#define LFS_NO_DEBUG
#define LFS_NO_WARN
#define LFS_NO_ERROR
#define LFS_NO_ASSERT
#define LFS_MULTIVERSION
