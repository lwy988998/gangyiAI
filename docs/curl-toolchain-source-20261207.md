# curl 分发工具链来源材料核对

2026年12月7日补齐了 curl 8.22.0_1 官方 Windows 分发清单尚缺的三项工具链来源材料。取得源码和摘要核对已完成；实际 curl 同次构建的完整来源映射、上游二进制重建及全产品依赖冻结仍未完成。机器结果见[来源摘要](curl-toolchain-source-20261207.json)。2026年12月3日的[旧快照](dependency-source-snapshot-20261203.json)保留当时结果，不改写成新机重新执行。

## 固定来源与取得结果

| 材料 | 固定身份与校验 |
| --- | --- |
| llvm-mingw 20260826 构建源码 | [固定提交](https://github.com/mstorsjo/llvm-mingw/tree/14614551fb5fc0f725933e4959c75c06d347acfa)，完整Git对象校验通过，导出源码tar 471,040字节 |
| MinGW-w64 源码 | 构建脚本指定[完整提交](https://github.com/mingw-w64/mingw-w64/tree/a3d708261d5ba659205067cb82cae36e7ae8bbb0)，完整Git对象校验通过，导出源码tar 142,929,920字节 |
| LLVM 23.1.0 源码 | [官方发行](https://github.com/llvm/llvm-project/releases/tag/llvmorg-23.1.0)的完整源码归档179,140,728字节，SHA-256 `ab1f0e3ec52448c33e8782eaf0422504b87c7b016b22514653ee0d8fcee479ff`，与官方资产摘要一致 |
| 清单指定的实际工具链归档 | [官方发行](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260826)中的 `llvm-mingw-20260826-ucrt-ubuntu-22.04-x86_64.tar.xz`，83,880,560字节，SHA-256 `cee8d2ce3da5145ce4dc882e70d0b0719a783d53a99752c60948fc0659975a65`，与官方资产摘要一致 |

取得的是 curl 清单指定的 Linux UCRT 工具链归档，没有用本机 Windows GCC 替代。只读取内容，未执行归档里的程序或上游构建脚本，未替换本机编译环境。

llvm-mingw 标签对象为 `993b5219b769cc59cb9b48be56e5edfd9e5c6226`，解引用到上述构建源码提交。九份构建脚本、工作流及Dockerfile的原字节与固定Git blob身份一致。`build-llvm.sh`默认使用 `llvmorg-23.1.0`；LLVM标签解引用到 `ea7d852a70e8bdfaf601d6626a760f9771b2c4b4`。`build-mingw-w64.sh`直接指定上述MinGW提交，没有根据版本号猜最终标签。

MinGW固定源码的 `_mingw_mac.h` 标为15.0.0、状态为 **alpha**。分发清单只有15.0.0，不能将它写成MinGW 15最终版来源。一次Git标签搜索未找到15.0.0匹配项，不作为不存在任何标签的证明。

## 原字节比对范围

- LLVM发行源码中的版本文件、CUDA运行包装头及根许可证，与固定LLVM提交的三份Git blob一致。版本文件为23.1.0。没有逐文件比对整个LLVM源码归档与Git导出。
- 工具链归档中的MinGW版本头、Clang CUDA运行包装头、根许可证，与上述固定源码对应文件原字节一致，三项通过。
- 以上三个工具链文件只提供局部来源映射，不能由此推断所有编译器、链接器和运行库实现的构建来源都已证明。

LLVM标签由GitHub API报告签名验证有效；本轮没有在本机执行密码学验签。llvm-mingw标签为未签名，不把归档摘要一致写成签名验证通过。

## 同次构建证据缺口

查到固定构建提交上的[push构建32955800518](https://github.com/mstorsjo/llvm-mingw/actions/runs/32955800518)和[发行执行33005671823](https://github.com/mstorsjo/llvm-mingw/actions/runs/33005671823)，元数据均为成功。查询prepare、linux-stage1、linux、upload-release四份作业日志均返回HTTP410，没有将失效日志当作已读。

固定工作流对 push 使用脚本默认版本，对 schedule/workflow_dispatch 可覆盖为分支提交。发行工作流选择成功的 push 构建。当前仍缺 llvm-mingw 自身这次构建的直接修订日志或参数档案。随后已找到使用该工具链归档的 curl 发布作业，确认了 curl 的实际构建提交、配置和补丁。完整传递依赖和产品级冻结仍待验证。[curl 发布作业核对](curl-distribution-source-20261207.md)

## 本机材料与验证边界

材料保存在本机迁移证据目录的 `curl-toolchain-evidence`：官方发行元数据、固定源码Git对象与导出tar、两份发行归档、九份builder文件、作业元数据与410响应、来源采集和局部比对报告。机器摘要保留各文件与归档的SHA-256。

采集及局部来源检查均退出0；首次按猜测路径读取MinGW模板失败，随后使用Git树列出的实际 `mingw-w64-headers/crt/_mingw_mac.h` 完成核对，没有把前面的失败写成通过。本轮没有重编或安装产品、没有远端CI、付费模型请求0次；桌面仍为已验证的2f6d470候选。
