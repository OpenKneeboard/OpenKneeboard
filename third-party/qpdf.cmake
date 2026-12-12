find_package(qpdf CONFIG GLOBAL)
if (NOT qpdf_FOUND)
  return()
endif ()

add_library(qpdf_wrapper INTERFACE)
target_link_libraries(qpdf_wrapper INTERFACE qpdf::libqpdf)
add_library(ThirdParty::QPDF ALIAS qpdf_wrapper)

# As of 2026-12-12, QPDF's vcpkg port pulls in zlib and jpeg, but - at least in static
# debug builds - does not set the link path correctly. This results
# in attempting to link against `zsd.lib` but it not being found. Fix this up

set_target_properties(qpdf::libqpdf PROPERTIES INTERFACE_LINK_LIBRARIES "")

find_package(ZLIB REQUIRED)
find_package(JPEG REQUIRED)
target_link_libraries(
        qpdf::libqpdf
        INTERFACE
        ZLIB::ZLIB
        JPEG::JPEG
)