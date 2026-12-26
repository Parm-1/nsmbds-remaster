# Fetch the scaler into the build directory. A local xbrzscale checkout
# can be supplied with FETCHCONTENT_SOURCE_DIR_SD_XBRZ.
include(FetchContent)
FetchContent_Declare(sd_xbrz
    GIT_REPOSITORY https://github.com/atheros/xbrzscale.git
    GIT_TAG a2d8dce723e8fab548bf8460b46eeebfc64abca6
    GIT_SUBMODULES ""
    SOURCE_SUBDIR xbrz)
FetchContent_MakeAvailable(sd_xbrz)
if(NOT EXISTS "${sd_xbrz_SOURCE_DIR}/xbrz/xbrz.cpp")
    message(FATAL_ERROR "Expected xbrz/xbrz.cpp inside the xbrzscale checkout")
endif()
