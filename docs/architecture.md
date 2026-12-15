# 项目架构与开发入口

项目以一个 C++17 服务运行教学、课程和资料库功能。Windows 启动器与资料阅读器各自生成可执行文件。服务内部按职责编译成静态库，使用同一个 SQLite 档案，无需为各模块单独部署进程。

## 从一次课堂请求开始

1. [服务入口](../src/main.cpp) 读取配置，打开数据库并迁移表结构，注册教学工具和路由，启动学习主控。
2. [请求中间件](../include/local_request_guard.hpp) 检查本机请求。WebSocket 握手也调用同一检查逻辑。HTTP 处理器负责解析参数、校验请求体和返回状态码。
3. [学习操作](../src/application/learning_actions.cpp) 组装本机档案可见的课程、提交课堂任务、读取任务快照，并处理计划变更。这里使用数据库和业务对象，不依赖 Crow。
4. [教学主控](../src/learning_agent.cpp) 处理任务。前端通过任务编号和已收到的事件序号继续订阅，重连时无需再次提交同一个问题。教学协议见 [AI 教学主控](ai-controller.md)。

## 修改入口

| 改动 | 主要文件 | 重点检查 |
| --- | --- | --- |
| 首页、学习页和课程页面 | [pages_routes.cpp](../src/http/pages_routes.cpp)、[page_renderer.cpp](../src/page_renderer.cpp) | 服务端渲染、脚本顺序 |
| 我的 AI、资料库、独立聊天 | [personal_routes.cpp](../src/http/personal_routes.cpp)、[my_ai_pages.cpp](../src/my_ai_pages.cpp) | 档案、资料引用、会话 |
| 课堂、练习、复习与学习步骤 | [learning_routes.cpp](../src/http/learning_routes.cpp) | 题目作用域、进度恢复 |
| 周计划、时间安排与画像 | [planning_routes.cpp](../src/http/planning_routes.cpp) | 计划确认、撤销 |
| 主控任务与 AI 活动 | [agent_routes.cpp](../src/http/agent_routes.cpp) | 事件提交、取消、快照 |
| 试卷解析 | [exam_routes.cpp](../src/http/exam_routes.cpp) | 试卷、页面和附件读取 |
| 深度课堂 | [deep_course_routes.cpp](../src/http/deep_course_routes.cpp) | 每个写入动作的字节上限与错误格式 |
| 课程、对话、学习记录与进度 | [courses_routes.cpp](../src/http/courses_routes.cpp) | 课程状态、匿名进度兼容 |
| 健康检查、静态资源和本机退出 | [system_routes.cpp](../src/http/system_routes.cpp) | 资源目录边界、缓存和控制令牌 |
| 实时问答与任务订阅 | [sockets.cpp](../src/http/sockets.cpp) | 中止、断开、重连与退出 |

新增同类接口时，直接在相应的注册函数内声明。跨路由复用的参数解析放入 [request.cpp](../src/http/request.cpp)，不需要 HTTP 对象的跨业务操作放入 `src/application/`。若增加独立功能组，再更新 [注册声明](../src/http/routes.hpp)、服务入口和根构建清单。

## 状态与生命周期

- 主函数持有数据库、主控、Crow 应用和连接管理器。注册函数返回后回调仍会执行。共享数据库可按引用捕获，需要独立连接时按值保存数据库路径。
- [课程范围](../src/application/course_access.hpp) 根据数据库中的活动状态判断。旧版进度接口兼容空课程编号，必填课程编号的接口需另外检查非空。当前服务共用一份档案，匿名编号用于兼容历史进度，不能提供多用户隔离。
- `ClassroomSockets` 管理连接和异步任务。点击停止时请求取消教学任务，保留连接以发送终态。页面断开时解除发送目标、结束订阅，任务仍可按编号恢复。新任务启动时回收已完成的工作，服务退出时先清空发送目标，再在锁外等待剩余工作。
- [退出控制](../src/http/shutdown.hpp) 只启动一次退出线程。仅当监听地址为 `127.0.0.1` 且设置了控制令牌时，服务才注册内部退出接口。

## 前端与静态资源

课堂、学习流程、我的 AI 和资料库通过 [http-client.js](../public/http-client.js) 发送普通 JSON 请求。页面模板需先加载它，再加载消费脚本。省略数据时发起读取，提供数据时默认使用 POST。各页面可指定缓存策略、写入方法和失败提示。客户端保留 HTTP 状态码，不自动重放写入。文件上传、流式事件和需要单独取消的请求仍由原模块处理。

服务按工作目录查找 `public/`。服务和资料阅读器共用资源同步目标，增量构建也会更新脚本。只改静态文件时，可以单独同步资源。

```powershell
cmake --build build --target gangyi-public-assets
```

## 构建与验证

[Dependencies.cmake](../cmake/Dependencies.cmake) 负责第三方依赖、缓存校验及 Crow 补丁。[Core.cmake](../cmake/Core.cmake) 声明业务库依赖。可执行文件与测试直接链接所需目标，避免把同一个业务源文件列入多个编译清单。

```text
gangyiAI
└── gangyi-http
    ├── gangyi-pages
    └── gangyi-application
        └── gangyi-agent
            ├── gangyi-learning → gangyi-storage、gangyi-ai
            └── gangyi-exam     → gangyi-storage、gangyi-ai
```

图中省略了系统库、第三方库与生成资源。Crow 预编译头只用于 HTTP 库。旧规划模块 `gangyi-legacy-planning` 和独立生成器 `gangyi-generators` 可按需构建，常规服务不链接它们。Windows 启动器复用 `gangyi-launcher-support` 和 `gangyi-ai`。

在项目根目录使用 PowerShell 构建 Windows 学习增强试用版。需要 CMake、MinGW-w64 和 Inno Setup 6。首次构建需要下载依赖。

```powershell
.\scripts\build_windows.ps1 -Preview
```

构建脚本会核对运行时与公开资源，在 `dist/installer/` 生成安装包、免安装包和校验清单。
