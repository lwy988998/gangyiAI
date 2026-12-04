# 地图与经纬度探索

map_lab接入现有受控组件协议。默认两个自编赤道坐标，课程可固定2至12个来源地点；来源链接和时期仅保留课程材料，不自动核验事实。状态只提交两地点ID、探针经纬度及版本，固定坐标、来源、半径与结果均由服务端配置和计算取得，不能由学生覆盖。探索不评分。

用单位向量u、v的atan2(|u×v|,u·v)求球心角，再乘6371km，表示理想球面最短弧近似。反经线、重合、极点、对跖点保持有限；不使用平面图上线段长度测球面距离。短经度角取0至180度，不能直接作实际距离。极点经度不唯一，±180度表示同一条经线；图上不画交通路线，不推断时间、真实可达或历史因果。

背景为Natural Earth v5.1.2、提交f1890d9f152c896d250a77557a5751a93d494776的1:110m物理海岸线，134段/5128顶点，无国界或地形/人口/资源图层。上游GeoJSON、完整公开领域许可和SOURCE.json保留在public/vendor/natural-earth。GeoJSON SHA256为851f581ff5ffb844deed8ae1a9ce22e3c4bb3d74fa342cadb5d8e39b41ae7c3c，生成资源SHA为a50d60b55bd353f41b70b7e66240fea0643d22fd7314c28edaadf1a40c5a4f82；生成器同时核对Git blob。构建拒绝来源或派生文件摘要变化；许可文本按LF语义核对，分发保留原字节。运行不联网加载背景，不读取设备定位。

原始来源：[固定GeoJSON](https://github.com/nvkelso/natural-earth-vector/blob/f1890d9f152c896d250a77557a5751a93d494776/geojson/ne_110m_coastline.geojson)、[公开领域条款](https://www.naturalearthdata.com/about/terms-of-use/)、[NASA地球平均半径](https://nssdc.gsfc.nasa.gov/planetary/factsheet/earthfact.html)。这是平均半径球面近似，不称真实椭球精密测距。

核心C++/JS边界、共享案例与Schema、来源/生成/CMake篡改拒绝、1280/390浅深色/输入/键盘/本地刷新已验证。实际课堂提交、工具活动读取、同库重启、正式评价保持和本机原生构建另行核对，未通过前不称课堂闭环或已交付。完整地理其余能力及九科范围、真实模型与人工教学验收继续未完成，零付费请求。
