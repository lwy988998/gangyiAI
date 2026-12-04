# 完形自由填写候选

`cloze_lab`在共享词库和逐空候选之外支持`mode:free_text`。这仍是一种组件，类型总数保持24。自由填写必须使用`datasetId:course_cloze`、本课`fragments`和`sourceLabel`，不接受`options`、`gapOptions`、`allowReuse`或公开标准答案。原两种模式与默认示例保持兼容。

| 项目 | 行为 |
| --- | --- |
| 原文 | 1至20空，2至21个片段，每片不超过800个UTF8字节，总计16000字节；来源未自动核验 |
| 状态 | 仍为schemaVersion/contentVersion/choices/reasons/focusedGap五字段；自由填写的choices是原始文字或null，而非候选标识 |
| 填写 | 每空最多120个UTF8字节的单行文字；不裁剪、纠正大小写或改写原字，允许学生尝试词形和短语 |
| 理由 | 每空最多480字节，按空位绑定，属于学生解释而非已核验事实 |
| 空白 | 保留原始空格；允许的纯空格不计已填。单行空格表取自[Unicode17 White_Space](https://www.unicode.org/Public/17.0.0/ucd/PropList.txt)，换行、制表和分隔符被拒绝 |
| 回执 | gaps中的gapIndex、enteredText与reason绑定；passageWithChoices为兼容字段，在本模式中回填原始文字，不代表参考答案 |
| 结果 | filledCount/allFilled仅描述是否填写，correctness=null、scoringEligible=false；不自动判断词形、语法或掌握 |

输入框不在组合输入中途应用半成品；有效输入保持正文节点、焦点和光标。超限输入留在编辑框并明确提示，上次有效状态保留；组件内讨论按钮禁用，getState拒绝返回误导性的当前状态。修正或重置后恢复。该行为不把未应用内容伪装成已保存的学习证据。

摘要使用自由填写的`cloze_bound_fields_v3`，原选择模式仍用v2。近期事件的紧凑JSON最多32000字节，不重复原文与回填全文；原字和逐空理由位置保留。详细读取继续采用版本2字节分页、nextOffset和超大单项例外，完整已保存事件不改写；不恢复客户端此前按64KB上限移除的旧事件。

产品与最终原生冻结`7ddf4dd4e342f204521d8c2c4089db1587c03687`。只重编deep_course.cpp、learning_agent.cpp和agent_lessons.cpp，核对复用36对象，继承r13的全部流式修复；初步原生目录未作为验收产物，最终使用`native-final`。能力工具实际返回revision `2026-12-04-cloze-free-text-v3`、24类型及三个合法模式示例，三例经Schema验证；实际课堂系统消息断言发现编译后的自由填写规则。

程序和浏览器证据包括：原字/空白/短语/Unicode边界、候选混用和伪造字段拒绝、其他组件摘要mode不被解释、20空、长理由与摘要预算；1280/390浅深色、输入法、光标、超限、清空、卸载与静态本地恢复。输入、占位文字与说明的实际对比度均超过4.5。静态恢复不作为数据库恢复证据。

实际产品服务使用本机模拟提供方，验证原始填写与理由回传、完整末次活动读取、超长/材料/分数拒绝，63269字节长理由轨迹触发截断，近期摘要30902字节。提交后改为不同的未提交草稿，确认保存后关闭服务，在同库和无本地存储的新浏览器中恢复，正式评价不增。Linux唯一专项[47350030479](https://github.com/lwy988998/gangyiAI/actions/runs/47350030479)对同冻结提交的普通、ASan/UBSan、7项JS和3项材料构建保护成功；其余完整产品、Windows与发行作业跳过。

候选为[PR51](https://github.com/lwy988998/gangyiAI/pull/51)，尚未安装或发行，本机仍v5.7.2 r13。零付费模型调用；本机模拟不证明真实英语教学质量，不等于完成词形变化、完整词汇/语法/阅读/完形或真实音频听力。完整九科、依赖冻结、独立审查及用户人工验收按原计划继续。
