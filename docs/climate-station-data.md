# 课程站点月数据

`climate_lab` 保留默认 `illustrative_north` 的自编教学示例。新增 `course_station` 接受课程已提供的站点名称 `stationName`、单一年份 `year`、HTTPS出处 `sourceUrl`、十二项月平均气温 `temperaturesC`（°C）和十二项月累计降水 `precipitationMm`（mm）。数据只是课程提供，程序不抓取或自动认证来源，不把来源链接当作观测真实性证明。

缺测用 `null`，不填零、不插值。气温数值范围为−100至100，降水为0至20000；这是组件输入边界，不宣称是自然极值。布尔、文字、负降水、少于或多于十二个月以及不完整元数据均拒绝。学生只能更改两个比较月份，不能上报替换站点、年份、观测数组、来源或计算结果。

服务端按配置重算差值，有任一参与月份缺测时返回 `null`。所有结果标记 `course_provided_not_verified` 和探索不评分。前端保留负温、零降水与缺测的区别，缺测处断开折线，坐标范围随配置调整；缺测不绘制成零值，明细表保留缺测字样。单年月数据不表示多年平均、气候分类、因果或天气预测。

领域命名参考 NOAA [全球月汇总](https://www.ncei.noaa.gov/access/search/datasets/global-summary-of-the-month/) 的月平均气温/月累计降水口径，并与其[气候常值](https://www.ncei.noaa.gov/products/land-based-station/us-climate-normals)分开。该页面说明气候常值使用统一30年期；本组件没有把单年配置冒充多年常值。没有导入NOAA测量数据或图像。

本轮使用明示非实测的协议夹具。JavaScript共享用例、非法配置与伪造状态检查、Schema及1280/390组件浏览器覆盖负温、零降水、缺测差值、折线断点、较大降水、来源显示和按状态重新挂载。完整原生服务、课堂活动读取、同库进程重启和实际站点/真实教学仍待验，不能以组件重新挂载代替数据库恢复。已安装r7与已发布附件不变。
