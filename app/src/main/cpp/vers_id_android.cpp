/*
 * similar/main/vers_id.cpp expects SCons to pass the build environment as
 * character lists (DESCENT_<NAME>) and the list of names (DXX_RBE). newdemo.cpp
 * records them in demo files. The CMake build defines fixed values here.
 */
#define D2DS_STR_android 'a','n','d','r','o','i','d','-','c','m','a','k','e',0
#define DESCENT_CXX          'C','X','X','=','c','l','a','n','g','+','+',0
#define DESCENT_CPPFLAGS     D2DS_STR_android
#define DESCENT_CXXFLAGS     D2DS_STR_android
#define DESCENT_LINKFLAGS    D2DS_STR_android
#define DESCENT_CXX_version  'N','D','K',' ','2','9','.','0','.','1','4','2','0','6','8','6','5',0
#define DESCENT_LINK         'l','d','.','l','l','d',0
#define DESCENT_LINK_version D2DS_STR_android
#define DESCENT_git_status   0
#define DESCENT_git_diffstat 0
#define DXX_RBE(A) A(CXX) A(CPPFLAGS) A(CXXFLAGS) A(LINKFLAGS) A(LINK_version) A(CXX_version) A(LINK) A(git_status) A(git_diffstat)
#include "similar/main/vers_id.cpp"
