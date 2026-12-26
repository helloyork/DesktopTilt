// The version, in one place: the three programs, their file properties, the installed-apps entry.
// Read by the resource compiler too, so only #defines in here.
#define DT_VERSION_MAJOR 0
#define DT_VERSION_MINOR 3
#define DT_VERSION_PATCH 4
#define DT_COMPANY "helloyork"

#define DT_STR2(x) #x
#define DT_STR(x) DT_STR2(x)
#define DT_VERSION DT_STR(DT_VERSION_MAJOR) "." DT_STR(DT_VERSION_MINOR) "." DT_STR(DT_VERSION_PATCH) "-alt-tab.preview.2"
