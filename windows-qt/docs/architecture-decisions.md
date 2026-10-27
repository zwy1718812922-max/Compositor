# 原生迁移决策

2026-10-26，Asia/Shanghai。工作区 `E:\Compositor-qt`；旧工作区只读。

- 基线为固定快照 `323a21f12c6d9ed63aed98323742ff3f0b857bff`，回退材料见根目录迁移任务书。
- C++20、Qt 6.11.3、Qt Widgets、CMake、现有 MSVC 14.51。MSVC 2022 ABI Qt SDK 与本机编译器兼容性以实际编译运行核对。
- 仅获取官方 qtbase/qtsvg/qtimageformats，项目私有 SDK，无全局安装、Qt WebEngine、QML 或旧网页编辑内核。
- Qt Core/Gui 基础值类型可用于领域层；核心不依赖 Widgets。文档保留完整旧 JSON 元数据并以原生瓦片拥有像素，不以字段保留代替功能实现。
- 状态快照共享不可变瓦片，变更页写时复制；事务取消回滚且不创建历史。内容身份与单调 revision 分离，异步保存 token 绑定原快照。
- 原始状态和验证日志写入 `validation`，状态清单只在实际运行通过后更新。中间成果不作为完整交付。
- CPU 参考先行；GPU、ICC、PSD 已有原生实现和对应专项证据，具体范围见最新交接与功能矩阵。旧新公平性能及最终完整交付验证尚未齐，不以部分专项代替整域完成。

技术依据：[Qt CMake](https://doc.qt.io/qt-6/cmake-get-started.html)、[Windows 支持](https://doc.qt.io/qt-6/windows.html)。精确下载 SHA 记录在私有 SDK 的 `qt-download-lock.json`，冻结后复制为受版本管理的依赖锁。


Canvas blur的数学实现参考SVG三窗规范与Skia CPU算法说明（SkBlurEngine.cpp blob SHA a087bb7eb095f8ed696e68fc4bf986ed28bbccb5）：https://github.com/google/skia/blob/main/src/core/SkBlurEngine.cpp 。本地卷积使用前缀和整数算法，没有复制其C++扫描线类；小sigma按冻结基线行为验证，而非假定最新Skia策略。浮点位置采用显式双线性采样以避开Qt纯平移的取整。普通滤镜仍用原已冻结的另一种算法。


GPU合成只在通过正确性对照的采样范围启用，其他文档/变换/DPI仍可完整编辑并走CPU回退。数据始终由C++文档与分页像素持有，GPU纹理不作为唯一数据。源纹理64MiB/进程源与FBO合计128MiB为主动估算，不称作驱动显存上限；上下文销毁/reparent时先makeCurrent再释放所有者。视口背景与覆盖控件用设备DPI的QImage稳定采样，硬件内容直接present，不读回。

量化研究来源为Qt官方6.11分支的qcompositionfunctions.cpp/qdrawhelper_p.h/qdrawhelper_sse2.cpp：https://github.com/qt/qtbase/tree/6.11/src/gui/painting 。研究文件留在validation，不编译进产品；实现为本地GLSL数学与量化契约，实际Qt6.11.3像素对照证明行为范围，不把远端分支当成SDK源码的精确身份。Qt运行库继续动态链接，发行须附实际LGPL/GPL模块清单与相应资料。

选择数据只属于当前画布会话，不写入Windows工程格式，也不改原macOS格式。简单矩形布尔组合保持QPainterPath，灰度alpha选择用TiledImage，以128作为绘画路径与轮廓阈值；颜色选择的4通道容差/透明种子/四邻域/多种子算法由冻结旧模块精确对照。所有后台结果先核对owner、revision和请求序号再应用。


2026-10-27 渐变矩形边缘与旧GPU Canvas对齐：普通外轮廓按四边signed distance ramp，退化薄轮廓按剩余尺寸降低coverage，RGBA仅为预算内显示暂存，文档保留fill/shape参数。400真实旧WebView固定参考/100参数往返/6GUI流程按alpha1/premul2，见checkpoint-20261027-1348.md。数学策略核对官方Skia [QuadPerEdgeAA.cpp](https://raw.githubusercontent.com/google/skia/main/src/gpu/ganesh/ops/QuadPerEdgeAA.cpp) 与 [GrQuadUtils.cpp](https://raw.githubusercontent.com/google/skia/main/src/gpu/ganesh/geometry/GrQuadUtils.cpp)，没有复制其C++类。

2026-10-27 滤镜瓦片绘制改用独立原生 Skia C ABI（SkiaSharp.NativeAssets.Win32 4.153.1，锁定包/原生DLL/头文件SHA与对应源码commit）。只处理256瓦片的线性采样、SourceOver和AA剪裁；C++滤镜核、512分页源、任务取消与Qt界面保持原生。没有引入浏览器或.NET托管组件。110组独立旧软件参考通过，含32组一般仿射；证据 `validation/filter-skia-20261027-181831/core.xml`。保留全部原手工光栅失败证据，像素容差不变。最终容量/完整套件与包仍需对当前源验证。
