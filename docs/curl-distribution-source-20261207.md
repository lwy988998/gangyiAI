# curl Windows x64 分发的构建与源码核对

2026年12月7日已确认，产品使用的 `curl-8.22.0_1-win64-mingw.zip` 由 curl 官方 AppVeyor 作业 `x3pkrwba87fulp78` 生成。发布校验表、作业日志第 7812 和 12733 行与本机原始 8,691,604 字节 ZIP 的 SHA-256 一致，均为 `7f23b039f6ea4197362d4468e1a0e71428201222e1bef3b680d5ef7b2aefb714`。按归档 `BUILD-HASHES.txt` 核对的 124 项 ZIP 成员及仓库内对应文件全部通过，包括产品用的 `libcurl-x64.dll`，其 SHA-256 为 `10c8871b2188095c26b28767b4f99dc97d0f6fab58a70be47f6679cd9126b13f`。[官方历史校验表](https://curl.se/windows/dl-8.22.0_1/hashes.txt) · [发行指向的作业](https://curl.se/windows/dl-8.22.0_1/logurl.txt) · [作业原始日志](https://ci.appveyor.com/api/buildjobs/x3pkrwba87fulp78/log)

| 证据 | 观察结果 |
| --- | --- |
| 实际检出 | 日志第 3 行检出 `356abee2afd8f6bb1f9353d22721f68dd401c046`，对应 Git tree `6805c3ce91d9bc87f3b886ae05fecf22dc22a0e6` |
| 构建配置 | 第 1657 行设置 `main-canonsrc-werror-trurl-win`，第 6303、6306 行显示 Windows x64 UCRT、CMake/Ninja Release、Clang 23.1.0 与 `x86_64-w64-mingw32` 目标，启用共享库 |
| 实际补丁 | 日志第 2064 行应用 Brotli 补丁，第 2151–2154 行应用 Zstandard 补丁。固定构建提交没有 `curl.patch`；日志中五条应用记录均归属前两份补丁 |
| 构建脚本 | 固定归档内的八份工作流、脚本和补丁原始字节与检出的 Git blob 一致 |
| 工具链归档 | 本机的 `llvm-mingw-20260826-ucrt-ubuntu-22.04-x86_64.tar.xz` 与固定脚本及第 1926 行记录的实际下载摘要一致 |
| curl 头文件 | 分发内 12 份公开头文件与 curl 官方源码归档逐字节相同 |

上述行号按原始日志中的换行编号。固定构建仓库通过 Git 对象完整性检查，构建脚本 SHA-256 和补丁行号见机器摘要。[固定构建提交](https://github.com/curl/curl-for-win/commit/356abee2afd8f6bb1f9353d22721f68dd401c046) · [本机机器摘要](curl-distribution-source-20261207.json)

本机已取得分发列出的 13 项非工具源码或数据，包含转换工具 trurl 和 Firefox 证书数据。13 项原始归档或原文件的摘要均通过固定 `_versions.sh` 与作业日志核对。12月3日记录中 Brotli、PSL 和 zlib-ng 的本地 Git 导出归档采用不同的压缩封装。本次按上游公布的下载地址取得这三项归档，压缩文件本身也与当次构建记录的摘要一致。[官方构建输入](https://curl.se/windows/dl-8.22.0_1/urls.txt) · [12月3日历史快照](dependency-source-snapshot-20261203.json)

已取得并匹配 curl 分发的直接构建输入，未执行下载的构建脚本或重建 DLL。llvm-mingw 自身构建记录仍有缺口，PDFium 实际作业对应的内部源 revision 仍待证实，整产品依赖冻结继续进行。[工具链来源](curl-toolchain-source-20261207.md) · [PDFium 来源](pdfium-source-investigation-20261207.md)
