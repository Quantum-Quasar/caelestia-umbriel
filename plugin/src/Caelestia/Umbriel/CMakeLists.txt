enable_language(C)

pkg_check_modules(WaylandClient IMPORTED_TARGET wayland-client REQUIRED)
pkg_check_modules(WaylandProtocols wayland-protocols>=1.37 REQUIRED)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

# The generated code is in its own C target so our warning flags don't apply to it
set(protocol_sources)
foreach(protocol
    ext-foreign-toplevel-list/ext-foreign-toplevel-list-v1
    ext-image-capture-source/ext-image-capture-source-v1
    ext-image-copy-capture/ext-image-copy-capture-v1
)
    get_filename_component(name ${protocol} NAME)
    set(xml "${WAYLAND_PROTOCOLS_DIR}/staging/${protocol}.xml")
    set(header "${CMAKE_CURRENT_BINARY_DIR}/protocols/${name}-client-protocol.h")
    set(code "${CMAKE_CURRENT_BINARY_DIR}/protocols/${name}-protocol.c")

    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/protocols")
    add_custom_command(
        OUTPUT "${header}" "${code}"
        COMMAND "${WAYLAND_SCANNER}" client-header "${xml}" "${header}"
        COMMAND "${WAYLAND_SCANNER}" private-code "${xml}" "${code}"
        DEPENDS "${xml}"
        VERBATIM
    )
    list(APPEND protocol_sources "${header}" "${code}")
endforeach()

add_library(caelestia-umbriel-protocols STATIC ${protocol_sources})
set_target_properties(caelestia-umbriel-protocols PROPERTIES
    AUTOMOC OFF
    COMPILE_OPTIONS ""
    POSITION_INDEPENDENT_CODE ON
)
target_include_directories(caelestia-umbriel-protocols SYSTEM PUBLIC "${CMAKE_CURRENT_BINARY_DIR}/protocols")
target_link_libraries(caelestia-umbriel-protocols PUBLIC PkgConfig::WaylandClient)

qml_module(caelestia-umbriel
    URI Caelestia.Umbriel
    SOURCES
        umbriel.cpp
        umbrielipc.cpp
        umbrielobjects.cpp
        lockkeys.cpp
        capturesession.cpp
        toplevelview.cpp
    LIBRARIES
        Qt::Gui
        Qt::Quick
        Qt::Network
        caelestia-util
        caelestia-umbriel-protocols
        caelestia-services
    DEPENDENCIES
        QtQuick
        Caelestia.Services
)
