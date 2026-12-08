# 依赖源码取得状态（2026-12-03）

本记录补齐 curl 8.22.0_1 官方 Windows 分发构建清单中的十三项非工具组件源码或数据。所有归档/原文件已在生成快照时重新计算 SHA-256；明细见 [机器可读快照](dependency-source-snapshot-20261203.json)。本记录不表示整个产品依赖冻结完成，也不把分发包附带的工具当作主程序运行时依赖。

| 组件 | 版本 | 来源核对 |
| --- | --- | --- |
| zlibng | 2.3.3 | 固定Git对象 |
| zstd | 1.5.7 | 官方校验文件 |
| brotli | 1.2.0 | 固定Git对象 |
| psl | 2026-08-19 | 固定Git对象 |
| libpsl | 0.23.3 | 官方发行摘要 |
| nghttp3 | 1.18.0 | 官方发行摘要 |
| libressl | 4.3.2 | 官方校验文件 |
| ngtcp2 | 1.25.0 | 官方发行摘要 |
| nghttp2 | 1.70.0 | 官方发行摘要 |
| libssh2 | 1.11.1 | 官网与官方GitHub附件一致 |
| certdata | 2026-07-15 | 固定Git对象 |
| curl | 8.22.0 | 官方发行摘要 |
| trurl | 0.16.1 | 官网与官方GitHub附件一致 |

Brotli 的五个、libssh2 的三个、LibreSSL 的六十八个源码头文件与官方二进制分发 BUILD-HASHES 一致。zlib-ng 三份生成头文件已按固定源码模板和上游规则映射，与分发SDK及BUILD-HASHES逐字节一致，见[生成头文件映射](dependency-zlibng-header-mapping-20261203.json)。这只证明头文件生成映射；配置是与SDK结果一致的推断，尚未核验实际上游构建命令，也没有重建二进制。标签归档与 Git 导出的比较保留原始字节和可执行位；Windows 导出只对该命令关闭 autocrlf，没有改变用户全局配置。

部分旧发行缺少官方资产摘要：libssh2、trurl 分别核对官网和官方 GitHub 附件的原字节，并保留签名文件；没有将这种一致性核对写成 PGP 验证通过。Brotli、zlib-ng 和公共后缀表绑定固定提交并逐文件比较导出；Firefox 证书数据沿固定提交的树路径核对 Git blob 身份，保留内嵌许可证。

截至2026年12月3日，尚缺上游 curl 工具链来源材料、PDFium 精确源码映射及整个产品的统一依赖冻结核对；12月7日新增材料见下文。未执行下载源码的构建/安装脚本，未重建上游二进制，未把已下载签名当作已验证签名。资料追加到本机交付旁的记录文件，已发布 r7 ZIP 和本机安装文件未修改。真实教学和人工验收另行保留。

## PDFium 二进制证明与缓存校验

使用 GitHub CLI 对官方 `pdfium-attestation.json` 执行签名验证，限定 `bblanchon/pdfium-binaries`、`build-all.yml`、构建仓库提交 `5b4d6b2ede1c1b0e17f5dc7b996c42d68d534ca8` 和 GitHub 托管运行器，验证通过。证明的 Windows x64 归档 SHA-256 为 `51621bcc1d9be9ea448f4b84b0516862b928e3968d3fca899af1a6d6e2848d6d`；本机安装 DLL 与其中 DLL 逐字节摘要一致。该证明仅列打包仓库提交，没有提供 PDFium 内部源码提交，因此精确源码映射仍为未完成。

Windows 构建现在在使用现有缓存时也执行 `scripts/verify_pdfium_dependency.ps1`，按 `scripts/pdfium-8100-files.json` 核对签名覆盖归档的 48 个文件，包括 DLL、导入库、头文件和许可通知。存在缓存归档时另验其 SHA；没有归档时仍要求全部已提取文件匹配。源码导出同时保留验证脚本与固定清单，避免导出的构建缺少校验工具。

本机隔离验证：完整缓存通过；同字节数的 DLL 被替换、通知文件缺失及缓存归档被替换均被拒绝；无归档但完整且匹配的已提取缓存通过；导出 ZIP 中两项工具与原文件一致。没有为这项构建校验重复编译产品，以上不代替新提交的完整跨平台构建。

## 2026年12月7日来源推进

通过证明载荷定位同次上游构建 `38282963322`，实际 Windows x64 作业检出 `chromium/8100`。发行变更首条与当前官方分支均指向候选源码 `f51279699cb59754d1f49aef10eb8e825fe56532`；已取得固定 Git 对象、导出源码和 DEPS，并核对十份固定 builder 文件。应用上游两项相关补丁后，24份头文件及1份原始备份与实际 SDK 的完整 include 集合逐字节一致，见[来源核对](pdfium-source-investigation-20261207.md)与[逐文件摘要](pdfium-source-candidate-20261207.json)。

实际作业未直接记录内部源提交，签名证明也未绑定它，故候选不写成已证明的二进制内部源提交；完整源码映射和传递依赖冻结继续保留未完成。本轮未重新验签或重建二进制，也未变更已安装候选。

随后取得 curl 清单所指的 llvm-mingw 20260826 构建源码、其固定 MinGW 提交及 LLVM 23.1.0 完整发行源码。Linux 工具链归档和 LLVM 源码归档匹配官方资产摘要。九份构建文件 Git 身份、三份 LLVM 固定文件与三份工具链文件原字节核对通过。MinGW 头文件标明 15.0.0 **alpha**。llvm-mingw 自身同次构建的四份日志返回 410，直接构建修订证据仍缺。[工具链来源](curl-toolchain-source-20261207.md) · [机器摘要](curl-toolchain-source-20261207.json)

已将 curl Windows x64 分发 ZIP 的官方摘要和实际 AppVeyor 作业绑定，确认构建提交、配置、应用补丁与工具链归档。13 项非工具源码或数据原始归档摘要均与当次构建记录一致，124 个发行清单成员也与仓库内对应文件匹配。二进制可复现构建与全产品冻结尚未验证。[分发来源](curl-distribution-source-20261207.md) · [机器摘要](curl-distribution-source-20261207.json)

## 2026 年 12 月 8 日 PDFium Windows 依赖与许可

固定 Chromium build 源码复现了上游 Windows 补丁的行位置和偏移，测试字体归档的 SHA-1 与成员数匹配实际构建日志。已把该构建漏收的 libyuv 许可及专利授权原文加入包装清单，Windows 隔离打包及本机源码 ZIP 核对通过。PDFium 内部源提交及完整传递材料仍待确认。[来源与核对记录](pdfium-source-investigation-20261207.md)

## 2026 年 12 月 8 日 Windows 启动器依赖

- 本机实际构建的 `webview` 缓存检出 `3ab4b5d722438fc8a13e6ca830c5e2372d19a01d`，Git 树为 `54abccb1faf4fb04d5c891f97303efb3148560ea`。上游 `0.12.0` 的附注标签对象为 `782c12ccc3e9358c14a42b41baddbf50bfc28614`，解引用后指向同一提交。本机 `git fsck --strict` 通过，仓库随附许可与缓存许可的 SHA-256 相同。[上游发行](https://github.com/webview/webview/releases/tag/0.12.0)
- 本机 CMake 缓存显示启用了 `Microsoft.Web.WebView2` SDK `1.0.1150.38`。官方 NuGet 归档 SHA-256 为 `921c004bd1764b585496b2eb3eec0a59a9a98e698246f1d9a3f1c08d1d84ebd5`，计算的 SHA-512 与 NuGet 目录元数据相符。归档的 45 个文件与实际 CMake 缓存路径及原字节完全一致；仓库随附许可统一为 LF 后与发行包许可一致。归档包含 `.signature.p7s`，此次完成了官方摘要与文件匹配核对，未执行 NuGet 签名验证。[官方 NuGet 包](https://www.nuget.org/packages/Microsoft.Web.WebView2/1.0.1150.38) · [目录元数据](https://www.nuget.org/api/v2/Packages(Id=%27Microsoft.Web.WebView2%27,Version=%271.0.1150.38%27))
- Windows 默认构建现按上述提交获取 `webview`，并在下载 SDK 时检查固定 SHA-256。显式指定其它 SDK 版本或本地依赖路径仍由原有 CMake 选项控制。以上针对构建所用 SDK，Windows 系统上的 WebView2 Runtime 版本由设备更新策略决定。
- 独立 Windows 配置从官方地址取得 SDK 并通过摘要检查；同长度的单字节改动被 CMake 拒绝。另一次配置确认自定义版本声明和本地 SDK 路径仍可用。启动器和阅读器均编译通过，启动器在带现有运行库的隔离目录自检退出 0。

## 2026 年 12 月 8 日 Windows 核心依赖缓存

对照 `build_windows.ps1` 的五项预置归档及本机实际缓存，归档 SHA-256 均匹配脚本预置值。

| 依赖 | 缓存核对 |
| --- | --- |
| Crow 1.3.0 | [固定提交](https://github.com/CrowCpp/Crow/commit/537b44d3d3faa88095885c876aad2059d3315e93)的发行归档含 190 个文件。干净归档经项目正常 CMake 配置后，包含六个本地补丁头在内的全部文件与实际缓存原字节一致。 |
| nlohmann/json 3.11.3 | [固定提交](https://github.com/nlohmann/json/commit/9cca280a4d0ccf0c08f47a99aa71d1b0e52f8d03)的 ZIP、原发行 ZIP、实际缓存及 CMake 下载提取后的 1,090 个文件原字节一致。缺少本地缓存时，CMake 现下载固定提交的 ZIP 并校验 SHA-256 `42013e884a8a38d2a974619844a294de614dab4bc14e0ad23711ef4dacbb24c1`。独立在线配置已确认该路径可用。 |
| Asio 1.28.2 | [固定提交](https://github.com/chriskohlhoff/asio/commit/7609450f71434bdc9fbd9491a9505b423c2a8496)对应发行归档的 1,658 个文件与实际缓存一致。 |
| SQLite 3.53.4 | [官方合并源码包](https://www.sqlite.org/2026/sqlite-amalgamation-3530400.zip)的 4 个文件与实际缓存一致。 |
| curl 8.22.0_1 | [官方 Windows x64 发行归档](https://curl.se/windows/dl-8.22.0_1/curl-8.22.0_1-win64-mingw.zip)的 357 个文件与实际缓存一致。 |

独立配置使用上述 Crow 补丁和在线取得的 nlohmann/json 源码，编译并运行 `crow-websocket-registry` 与 `stream-cadence-metrics`，两项均通过。

Windows CMake 配置现在会在执行依赖脚本前核对这五个固定目录，共 3,299 个文件。按区分大小写的相对路径排序，每行记录文件原字节的 SHA-256、两个空格、正斜线分隔的相对路径和 LF，再计算整份清单的 SHA-256。文件缺失、增加或字节改动会使配置失败。Crow 的六份补丁头在补丁前可分别匹配原发行或已知补丁后的摘要，便于配置中断后继续。应用补丁后再核对完整结果。

Windows 的 SQLite 与 curl 选择上表中的精确目录，构建脚本也从同一 curl 目录取 CA 文件。预置目录不存在时，依赖各自沿用已有的下载或系统查找路径。校验发生在 CMake 配置时。自定义依赖路径、Linux 系统依赖与完整工具链仍需另行核对。

在导出的源码 ZIP 上完成 9 种配置验证。全新缓存、已打补丁的缓存、混合原版与补丁头的 Crow 和还原后的缓存均通过。修改 Crow 配置脚本、给 JSON 增加文件、改动 Asio 头、移除 SQLite 头及等长修改 curl DLL 均被拒绝，其中 Crow 在执行改动的脚本前即被拒绝。实际工作区重新配置、编译并通过 `crow-websocket-registry`。
