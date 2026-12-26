cmake_minimum_required(VERSION 3.5)

if(looki_BUILD_SHARED)
    add_library(lkgui SHARED)
else()
    add_library(lkgui)
endif()

target_compile_definitions(lkgui PRIVATE LKBUILD_GUI)
target_compile_features(lkgui PUBLIC cxx_std_23)

set(looki_GUIDIRS
    /lkgui/3rd
    /lkgui
    /lkgui/image
    /lkgui/math
    /lkgui/paint
    /lkgui/text
    /lkgui/rhi
)

if(WIN32)
    list(APPEND looki_GUIDIRS
        /lkgui/osspec/win
        /lkgui/osspec/win/direct2d
    )

    list(APPEND LKGUI_SOURCES
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3d11.h
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3d11.cpp
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3d12.h
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3d12.cpp
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/D3D12MemAlloc.h
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/D3D12MemAlloc.cpp
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3dhelper.h
        ${looki_SOURCE_DIR}/lkgui/rhi/d3d/lrhid3dhelper.cpp
    )
elseif(UNIX)
    list(APPEND looki_GUIDIRS
        /lkgui/osspec/unix
    )
    list(APPEND looki_GUIDIRS
        /lkgui/rhi
        /lkgui/rhi/vulkan
    )
endif()

foreach(subdir ${looki_GUIDIRS})
    aux_source_directory(${looki_SOURCE_DIR}${subdir} LKGUI_SOURCES)
    file(GLOB TMP_HEADERS ${looki_SOURCE_DIR}${subdir}/*.h ${looki_SOURCE_DIR}${subdir}/*.hpp)
    list(APPEND LKGUI_HEADERS ${TMP_HEADERS})
endforeach()

target_include_directories(lkgui PRIVATE ${looki_SOURCE_DIR})
target_sources(lkgui PRIVATE ${LKGUI_SOURCES} ${LKGUI_HEADERS})
target_link_libraries(lkgui lkcore ${looki_DEPEND_LIBRARIES})

# D3D12 后端需要的系统库
target_link_libraries(lkgui d3d12 dxgi dcomp d3dcompiler)

