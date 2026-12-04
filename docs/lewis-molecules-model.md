# 注册分子的 Lewis 电子对记账

本工作包补充完整化学范围中的分子与化学键探索，复用原受控组件、课程活动和草稿协议，不执行模型临时生成的代码。不是任意化学结构输入器，也不把电子式当作反应预测或稳定性证明。

领域依据为 OpenStax Chemistry 2e [7.3 Lewis Symbols and Structures](https://openstax.org/books/chemistry-2e/pages/7-3-lewis-symbols-and-structures) 与 [7.4 Formal Charges and Resonance](https://openstax.org/books/chemistry-2e/pages/7-4-formal-charges-and-resonance)。事实表、排版坐标、界面文案和计算实现均自行编写，没有复制教材图像或段落。只登记H₂、N₂、O₂、H₂O、NH₃、CH₄、CO₂七种中性分子，原子与可能连接固定。图示位置用于排版，不表达真实键长、键角或空间构型。

核查了开源[3Dmol.js](https://github.com/3dmol/3Dmol.js)及其[BSD-3-Clause许可证和捆绑来源](https://github.com/3dmol/3Dmol.js/blob/master/LICENSE)。该库主要用于分子三维显示及多种结构格式，本次需要受控的二维电子对记账，并不需要三维表面与结构文件解析。因此复用项目已有原生DOM/SVG能力，不引入该库或其代码，也不新增运行时联网依赖。今后真实三维/轨道能力另行评估，不能宣称本次已经提供。

唯一事实资料在public/lewis-molecules-data.js的标记JSON中，浏览器直接读取，CMake生成lewis_molecules_data.hpp供C++读取。资料身份lewis-molecules-20261204-v1。H/C/N/O的中性原子价电子数为1/4/5/6。每条注册连接可尝试0至3共享电子对，每原子0至4孤电子对；这些是输入边界，允许画出不合记账条件的尝试，不能把该尝试当作实际稳定分子。0共享对表示暂未画键，不意味着原子在真实条件下不相互作用。

配置固定moleculeId与datasetId，可选择initialBondOrders和initialLonePairs；数组必须匹配资料中的连接/原子数。探索状态只有schemaVersion、contentVersion、bondOrders、lonePairs、selectedAtom五项，不允许学生更换分子/资料或自报结果/分数。所有结果从课程固定资料和实际电子对重新计算。

分配电子数 = 2×（全部共享电子对＋全部孤电子对），各原子周围电子数 = 2×（连接到该原子的共享电子对＋本原子孤电子对）。形式电荷 = 中性原子价电子数−2×孤电子对−该原子的共享电子对总数。全体形式电荷之和恒等于预期总价电子数减去当前分配电子数；形式电荷不是实际电荷或氧化数。

H仅按二电子目标，注册C/N/O仅按八电子目标核对。这不是所有物质的普遍判据。lewisBookkeepingConsistent只合取电子总数相符和当前原子目标相符两项，不比较隐藏参考答案、不认定唯一解，不把形式电荷分离一律判错。例如CO₂的一单键/一三键及对应孤电子对也可满足这两项条件，仍须结合形式电荷、领域依据和模型局限讨论。

不支持离子、自由基、奇电子、扩展八隅体、金属、共振混合或轨道。O₂的配对Lewis示意不描述真实电子自旋与顺磁性。也不推断极性、键能、真实存在、反应或学生掌握。所有操作标为exploration、program_calculation、scoringEligible:false，解释由教学主控根据实际活动组织。

当前组件级检查通过：七种默认电子数及3500组电子记账不变量、无效/陈旧/伪造状态拒绝；24项学科与统一入口JS、共享用例和Schema；1280/390实际浏览器参数、总数与原子目标分离、键盘焦点、无效输入保留、重置、卸载和localStorage刷新。浅深色实际对比度通过并已查看截图。原生产品、课堂HTTP、同库进程重启/全新浏览器和真实模型教学尚待验证；不能把组件刷新称为数据库恢复。已安装及正式日期发行保持r9，不包含本工作包。
