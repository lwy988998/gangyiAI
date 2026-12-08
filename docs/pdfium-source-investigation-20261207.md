# PDFium 8100 固定源码与 SDK 核对

日期：2026年12月7日。此项推进 DEP-01，不表示整个依赖冻结完成，不改变已安装程序。机器可读结果见[候选源码与头文件摘要](pdfium-source-candidate-20261207.json)；此前的[签名验证记录](pdfium-binary-provenance-20261203.json)保留为历史，本轮没有重新执行密码学验签。

## 已取得的直接证据

- [官方发行](https://github.com/bblanchon/pdfium-binaries/releases/tag/chromium/8100)的 Windows x64 归档 SHA-256 仍为 `51621bcc1d9be9ea448f4b84b0516862b928e3968d3fca899af1a6d6e2848d6d`，证明文件仍为 `2a1895a363aa7006e406190f93bd6b036c5f52bdf09d4664f93e4e5632fd1fcf`。重新取得的证明文件与此前验签材料摘要一致。
- 解码证明载荷取得执行号 `38282963322/attempts/1`，不是仅凭相近日期猜测。载荷绑定构建仓库提交 `5b4d6b2ede1c1b0e17f5dc7b996c42d68d534ca8`，没有列出 PDFium 内部源码提交。
- 此次执行的 [Windows x64 作业](https://github.com/bblanchon/pdfium-binaries/actions/runs/38282963322/job/114924447725)记录实际命令 `gclient sync -r origin/chromium/8100 --no-history --shallow`，以及 `win/x64`、无 V8、共享库、版本 `157.0.8100.0`。该作业完成构建与上传；[发布作业](https://github.com/bblanchon/pdfium-binaries/actions/runs/38282963322/job/114993224468)下载同次执行的产物并生成证明和发行。
- 发行变更首条与本次读取的官方分支头都指向候选源码提交 [`f51279699cb59754d1f49aef10eb8e825fe56532`](https://pdfium.googlesource.com/pdfium/+/f51279699cb59754d1f49aef10eb8e825fe56532)，提交树 `5262bde6e919f0b62136d647ac3c568587dcd845`。从官方仓库按这个完整提交取得浅层 Git 对象，执行对象完整性校验并导出源码；没有执行下载所得的上游脚本。
- 候选源码的 `DEPS` 原字节 SHA-256 为 `c8fbdab15119dbdf2ff241e6332819977a08b0f28fbafdd35c558bf00cdca977`，其中固定 Chromium build 提交 `ebdaeefa62db7c40f27cacb0eb034db3a5cdb849`。这是后续检查构建补丁与传递依赖的定位依据，不是整个依赖闭包已取得的声明。

## 实际 SDK 的完整头文件集合

按[固定构建仓库](https://github.com/bblanchon/pdfium-binaries/tree/5b4d6b2ede1c1b0e17f5dc7b996c42d68d534ca8)的 `steps/03-patch.sh`、`steps/07-stage.sh`，将 `shared_library.patch` 和 `public_headers.patch` 作为数据应用到独立导出的候选源码。十份工作流、脚本和补丁分别按 Git blob 身份核对，文件原字节 SHA-256 也写入结果。

实际导出集合为 **24 个 `.h` 文件与 1 个 `fpdfview.h.orig`**。所有补丁后的头文件都与本机所用 SDK 逐字节一致；备份文件另与该提交的原始 `public/fpdfview.h` Git blob 逐字节比较，也一致。没有静默排除额外文件或仅比较去空白后的文本。

备份与实际日志相符：上游 GNU patch 带行偏移应用 `fpdfview.h` 补丁，而 stage 复制整个 public 目录。`.orig` 不是新的 API，也不是新机对已安装 SDK 的修改。

初次比对未通过，记录如下：先遇到 SDK 多出 `.orig`，再发现本机 Git 应用补丁把三个受影响文件写成 CRLF。处理时从固定 Git blob 恢复独立导出中的四个补丁目标，仅对重新应用补丁的命令传入 `-c core.autocrlf=false`，不修改用户持久 Git 配置；重新比对原字节通过。没有为了获得通过而归一化 SDK 字节。原始 SDK、DLL、安装目录均未改动。

## 12 月 8 日 Windows 构建依赖与许可核对

- 从 Chromium 官方 Git 取得 `DEPS` 固定的 build 提交 `ebdaeefa62db7c40f27cacb0eb034db3a5cdb849`，通过 `git fsck --strict`。用固定的 `win/build.patch` 对 `toolchain/win/toolchain.gni` 执行 GNU patch 试应用，关闭模糊匹配，复现了正式作业记录的第 277 行和 25 行偏移。试应用前后源文件摘要一致。[固定 build 源码](https://chromium.googlesource.com/chromium/src/build/+/ebdaeefa62db7c40f27cacb0eb034db3a5cdb849) · [补丁](https://github.com/bblanchon/pdfium-binaries/blob/5b4d6b2ede1c1b0e17f5dc7b996c42d68d534ca8/patches/win/build.patch)
- 取得 `DEPS` 固定的测试字体仓库 `7f51783942943e965cd56facf786544ccfc07713`，其中摘要文件的 SHA-1 值与日志实际下载值 `cd96fc55dc243f6c6f4cb63ad117cad6cd48dceb` 相同。从日志注明的官方存储桶取得 26,759,650 字节归档，SHA-1 和 33 个归档成员与日志一致。[固定字体摘要](https://chromium.googlesource.com/chromium/src/third_party/test_fonts/+/7f51783942943e965cd56facf786544ccfc07713/test_fonts.tar.gz.sha1)
- Windows x64 作业记录 `libyuv_internal.lib` 构建成功，随后采集许可时报告 `Unknown library libyuv`。核对签名覆盖的官方归档后，确认其中没有 libyuv 通知。已从候选 `DEPS` 固定的 libyuv 提交 `eb8eda9c7973704d1103a535059224df7a6063b5` 保存原始 `LICENSE` 和 `PATENTS`，纳入项目现有第三方通知清单。[上游作业警告](https://github.com/bblanchon/pdfium-binaries/actions/runs/38282963322/job/114924447725) · [固定 libyuv 许可](https://chromium.googlesource.com/libyuv/libyuv/+/eb8eda9c7973704d1103a535059224df7a6063b5/LICENSE)
- 本机 Git 的默认换行转换曾使打包校验失败。已从 Git blob 恢复通知原字节，并仅对这两份通知关闭换行转换。随后用现有 Windows 打包脚本在隔离目录核对 60 份通知和 8 份运行文件，确认新增通知与上游 Git blob 逐字节一致。另核对本机源码 ZIP 内的两份通知和交接文件排除情况。现用安装目录和上游缓存均未修改。

## 尚缺的证据

当前分支头与发行变更首条可相互印证候选来源，但当前分支状态不能代替过去构建时的检出提交证据。实际构建日志只显示分支，签名载荷只显示 builder 提交；所以 `candidateSourceCommit` 有值，`sourceCommitMappingComplete` 仍为 `false`。完整头文件一致也不能证明每个内部实现文件都来自同一提交。

同次构建日志记录生成 `build/util/LASTCHANGE` 与 `pdfium.dll.pdb`，未显示内部源提交。正式 Windows x64 归档的 53 个成员（含目录）均未提供这两项，公开作业产物列表请求返回 HTTP 403。传递依赖与工具链仍需完成材料核对，PDFium 二进制未重建。

本机材料位于迁移证据目录 `pdfium-source-evidence`：原始证明文件、规范化为 LF 的两份公开作业日志、发行/作业元数据、候选 Git 对象与源码导出、十份 builder 文件、一次性核对脚本和结果。结果中保留这些证据文件摘要。此次仅检查新取得的来源材料，没有重复编译产品或执行未受影响的产品回归，真实模型调用为零。
