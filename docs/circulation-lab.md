# 正常成年人双循环观察

circulation_lab补人体/器官/过程中的双循环子能力，按右心房→右心室→肺动脉→肺毛细血管→肺静脉→左心房→左心室→体动脉→组织毛细血管→体静脉→右心房的简化路线观察，比较四类动静脉的相对心脏流向与相对含氧情况。动静脉按流向区分，肺动脉含氧相对低、肺静脉相对高。

事实记录依据OpenStax Anatomy and Physiology 2e的19.1、20.1、20.5核对后自编中文表述和流程，未复制图片或解剖位置。唯一事实JSON位于public/circulation-data.js，浏览器冻结读取、CMake生成circulation_data.hpp供C++读取。构建拒绝标记重复、节点缺失/重复、断裂顺序、非注册模型及危险原始字符串分隔符；失败重配置保留旧头文件。

默认datasetId为human-double-circulation-20261204-v1；配置step为0至20整数，selectedVesselId/comparisonVesselId只接受pulmonary_artery、pulmonary_vein、systemic_artery、systemic_vein。学生状态严格只含这三个字段及schemaVersion、contentVersion；来源、器官功能、方向、相对含氧和重放结果由程序取得，不接受自报血氧百分比、时间或成绩。展示步数及回到起点次数不是生理时长或心动周期，真实循环不因20步界限停止。

当前仅正常成年人主循环的概略拓扑，非解剖比例模型。省略瓣膜、微小血管、冠脉/门脉等支路，不表示这些结构不存在；不用于胎儿/病理分流，不给出血压、血氧百分比、流速或诊断。不把点击、步进或完成展示当成学习掌握，探索不评分；其余人体器官/过程和完整生物范围继续未完成。

来源：[19.1心脏解剖与双循环](https://openstax.org/books/anatomy-and-physiology-2e/pages/19-1-heart-anatomy)、[20.1血管分类](https://openstax.org/books/anatomy-and-physiology-2e/pages/20-1-structure-and-function-of-blood-vessels)、[20.5循环路线](https://openstax.org/books/anatomy-and-physiology-2e/pages/20-5-circulatory-pathways)。

21个步进位置、16种血管比较、共享前后端案例与Schema、23类型能力、3项资料构建保护、5项提示保护、1280/390浅深色/键盘/本地刷新/重置/卸载通过。三个受影响原生单元严格编译，36对象按SHA复用；293公开资源、58通知、502干净源码核对。实际HTTP课堂确认当前结构及血管比较进入模型上下文，工具分页读取末次活动，自报血氧拒绝；提交后另存不同未提交草稿，同库重启/全新浏览器无localStorage恢复，正式评价不增。

冻结7693fc1的Linux专项47320491498通过：普通及ASan/UBSan各一次，3项JS和3项资料构建检查通过；明确跳过原Windows、完整Linux、地图核心、提示和发行作业，未重复整套产品验收。此专项不替代整个产品的跨平台总验。当前候选未安装/发布、未作真实模型教学或人工验收；桌面保持r11，地图首轮草稿超时原因仍未确认。全部开发验证零付费模型请求。
