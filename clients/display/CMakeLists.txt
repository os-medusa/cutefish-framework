cutefish_add_client(display TARGET DisplayClient
    SOURCES
        display_client.cpp
        output_color.cpp
        icc_file.cpp
        night_light.cpp
        output_model.cpp
        screen.cpp
    HEADERS
        display_client.h
        output_color.h
        icc_file.h
        display_types.h
        night_light.h
        output_model.h
        screen.h
)

# The public C++ DisplayClient/Screen are value types in consumer binaries.
# The new preview ownership state changes their layout; an old Core binary
# must not silently load the incompatible library under lib*.so.1.
set_target_properties(cutefish-display-client PROPERTIES VERSION 2.0 SOVERSION 2)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
