// Octane - version information. Octane is a modified version of Kerosene by ACDevkit (MIT): the KEROSENE_ values below
// are the Kerosene version it is built on (addons, installers and other copies read them), OCTANE_VERSION is its own.
// Bump these for every build you hand out, and add a CHANGELOG.md entry.
#pragma once

#define OCTANE_NAME             "Octane"
#define OCTANE_VERSION          "1.1.0"         // Octane's own version: shown in the menu, compared by the update check

// The version whose markNew() rows show the NEW tag. The simulator sets Kerosene's "0.11.0" to check the tags on its rows.
#ifndef OCTANE_NEW_VERSION
#define OCTANE_NEW_VERSION      OCTANE_VERSION
#endif

#define KEROSENE_NAME           "Kerosene"
#define KEROSENE_VERSION_MAJOR  0
#define KEROSENE_VERSION_MINOR  11
#define KEROSENE_VERSION_PATCH  0
#define KEROSENE_VERSION_TAG    "alpha"          // "alpha", "beta", "rc1", "" for a release
#define KEROSENE_VERSION_STRING "0.11.0-alpha"

// The one game build every address-free native id in this plugin was checked against.
#define KEROSENE_GAME_BUILD     1794606036u      // Xbox Series 1.0.2.1 (game_scarlett_master.exe PE timestamp)
#define KEROSENE_GAME_BUILD_STR "Xbox Series 1.0.2.1"
