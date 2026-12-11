set(dc_portal_requires esp_http_server esp_timer esp_netif esp_wifi app_update esp_partition lwip mbedtls
    dc_wifi dc_evlog)
# ESP-IDF 6 has no json component: idf_component.yml adds espressif/cjson there.
if(IDF_VERSION_MAJOR LESS 6)
    list(APPEND dc_portal_requires json)
endif()

idf_component_register(
    SRCS "dc_portal.c" "dc_portal_console_stream.c" "dc_portal_dns.c"
    INCLUDE_DIRS "include"
    REQUIRES ${dc_portal_requires}
)

# dc_ui is optional. A product that gives serve_page can leave dc_ui out of its manifest.
# Then the image has no shared SPA. ESP-IDF links dc_ui only if it is in the build.
idf_component_optional_requires(PRIVATE dc_ui)
idf_build_get_property(build_components BUILD_COMPONENTS)
if(dc_ui IN_LIST build_components)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DC_PORTAL_HAVE_DC_UI=1)
endif()
