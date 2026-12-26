cmake_minimum_required(VERSION 3.5)


add_executable(lktestsignal ${CMAKE_CURRENT_SOURCE_DIR}/testsignal.cpp)
target_include_directories(lktestsignal PRIVATE ${looki_SOURCE_DIR})
target_link_libraries(lktestsignal lkentrypoint lkcore)


list(APPEND TESTWIN_FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/edeviceuser.h
    ${CMAKE_CURRENT_SOURCE_DIR}/edeviceuser.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/testwin.cpp
)

add_executable(lktestwin ${WINENTRY} ${TESTWIN_FILES})
target_include_directories(lktestwin PRIVATE ${looki_SOURCE_DIR})
target_link_libraries(lktestwin lkentrypoint lkcore lkgui lkwidgets lkmedia lknetwork lksql lksvg)
lrcc_add_resources(lktestwin ${CMAKE_CURRENT_SOURCE_DIR}/res.lrc)


# lkmedia 测试程序：独立 GUI 窗口，验证 LVideoWidget + 当前平台的视频后端。
# 保留 console 子系统，便于直接看到 lWarn() 的日志输出。
# 用法：lktestvideo [视频路径]
if(looki_BUILD_VIDEO)
    add_executable(lktestvideo ${CMAKE_CURRENT_SOURCE_DIR}/testvideo.cpp)
    target_include_directories(lktestvideo PRIVATE ${looki_SOURCE_DIR})
    target_link_libraries(lktestvideo lkentrypoint lkcore lkgui lkwidgets lkmedia)
endif()

# 独立 D3D12 RHI 测试程序：直接创建 LWindow + SwapChain 并持续绘制三角形。
if(WIN32 AND looki_BUILD_3D)
    add_executable(lktestrhi ${CMAKE_CURRENT_SOURCE_DIR}/testrhi.cpp)
    target_include_directories(lktestrhi PRIVATE ${looki_SOURCE_DIR})
    target_link_libraries(lktestrhi lkentrypoint lkcore lkgui lkwidgets)

    # lk3D Basic Shapes 示例（仿 Qt3D basic shapes）：L3DRhiWidget 离屏渲染 + Phong 光照。
    add_executable(lktestl3dbasicshapes ${CMAKE_CURRENT_SOURCE_DIR}/testlk3dbasicshapes.cpp)
    target_include_directories(lktestl3dbasicshapes PRIVATE ${looki_SOURCE_DIR})
    target_link_libraries(lktestl3dbasicshapes lkentrypoint lkcore lkgui lkwidgets lk3D)

    # add_executable(lktestd3d12 ${CMAKE_CURRENT_SOURCE_DIR}/testd3d12.cpp)
    # target_include_directories(lktestd3d12 PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestd3d12 lkentrypoint lkcore lkgui)

    # # 独立 D3D11 RHI 测试程序，覆盖 swapchain/PSO/SRB/纹理上传/深度绘制。
    # add_executable(lktestd3d11 ${CMAKE_CURRENT_SOURCE_DIR}/testd3d11.cpp)
    # target_include_directories(lktestd3d11 PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestd3d11 lkentrypoint lkcore lkgui)

    # # lk3D 框架冒烟测试：ECS 场景 + FrameGraph + Logic/Render Aspect + LRhi 绘制。
    # add_executable(lktestlk3d ${CMAKE_CURRENT_SOURCE_DIR}/testlk3d.cpp)
    # target_include_directories(lktestlk3d PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3d lkentrypoint lkcore lkgui lk3D)

    # # lk3D Input Aspect 测试：键盘/鼠标 → Action/Axis 驱动场景。
    # add_executable(lktestlk3dinput ${CMAKE_CURRENT_SOURCE_DIR}/testlk3dinput.cpp)
    # target_include_directories(lktestlk3dinput PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3dinput lkentrypoint lkcore lkgui lk3D)

    # # lk3D FrameGraph 测试：Viewport / LayerFilter / 混合 / 深度状态。
    # add_executable(lktestlk3dframegraph ${CMAKE_CURRENT_SOURCE_DIR}/testlk3dframegraph.cpp)
    # target_include_directories(lktestlk3dframegraph PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3dframegraph lkentrypoint lkcore lkgui lk3D)

    # # lk3D 架构测试：变更事件 / 后端节点映射 / Job 依赖图调度。
    # add_executable(lktestlk3djobs ${CMAKE_CURRENT_SOURCE_DIR}/testlk3djobs.cpp)
    # target_include_directories(lktestlk3djobs PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3djobs lkentrypoint lkcore lkgui lk3D)

    # # lk3D 资产测试：内置几何体 / 纹理 / glTF 加载。
    # add_executable(lktestlk3dassets ${CMAKE_CURRENT_SOURCE_DIR}/testlk3dassets.cpp)
    # target_include_directories(lktestlk3dassets PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3dassets lkentrypoint lkcore lkgui lk3D)

    # # lk3D 纹理渲染测试：验证纹理上传与采样链路。
    # add_executable(lktestlk3dtexture ${CMAKE_CURRENT_SOURCE_DIR}/testlk3dtexture.cpp)
    # target_include_directories(lktestlk3dtexture PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestlk3dtexture lkentrypoint lkcore lkgui lk3D)

    # # lk3D widget 骨骼动画示例：LMainWindow + L3DRhiWidget。
    # add_executable(lktestl3dskinningwidget ${CMAKE_CURRENT_SOURCE_DIR}/testl3dskinningwidget.cpp)
    # target_include_directories(lktestl3dskinningwidget PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestl3dskinningwidget lkentrypoint lkcore lkgui lkwidgets lk3D)

    # L3DWindow + LWindowContainer 正确挂载时序示例。
    # add_executable(lktestl3dwindowcontainer ${CMAKE_CURRENT_SOURCE_DIR}/testl3dwindowcontainer.cpp)
    # target_include_directories(lktestl3dwindowcontainer PRIVATE ${looki_SOURCE_DIR})
    # target_link_libraries(lktestl3dwindowcontainer lkentrypoint lkcore lkgui lkwidgets lk3D)
endif()
