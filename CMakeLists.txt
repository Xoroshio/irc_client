cmake_minimum_required(VERSION 4.2)
project(irc_client)

add_compile_definitions(ASIO_STANDALONE)

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/openssl)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include/asio/ssl)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/src)

set(OPENSSL_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include)
include_directories(${OPENSSL_INCLUDE_DIR})

set(CMAKE_CXX_STANDARD 20)

if(WIN32)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -static -static-libgcc -static-libstdc++")
endif()

add_executable(irc_client main.cpp
        src/PacketDecoder.cpp
        src/PacketDecoder.h)

set(PATH_TO_LIBSSL ${CMAKE_CURRENT_SOURCE_DIR}/include/libssl.lib)
set(PATH_TO_LIBCRYPTO ${CMAKE_CURRENT_SOURCE_DIR}/include/libcrypto.lib)

target_link_libraries(irc_client PRIVATE
        ${PATH_TO_LIBSSL}
        ${PATH_TO_LIBCRYPTO}
)

if(WIN32)
    target_link_libraries(irc_client PRIVATE ws2_32 wsock32)
endif()

add_custom_command(TARGET irc_client POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/bin/libssl-4-x64.dll"
        "${CMAKE_CURRENT_BINARY_DIR}/libssl-4-x64.dll"
)

add_custom_command(TARGET irc_client POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/bin/libcrypto-4-x64.dll"
        "${CMAKE_CURRENT_BINARY_DIR}/libcrypto-4-x64.dll"
)
