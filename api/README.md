# Vendored third-party libraries

This directory contains third-party libraries the legacy modules depend
on. **Each retains its own upstream license**, which is not superseded by
the project's MIT license.

| Library | Role | License |
| --- | --- | --- |
| YAML-CPP | configuration parsing | MIT |
| SPDLog | logging (legacy modules) | MIT |
| ConcurrentQueue | concurrent queue (moodycamel) | BSD-2 / BSL-1.0 |
| HP-Socket | networking framework | Apache-2.0 |
| CTP / REM / YD / OES / XTP | broker/exchange trading SDKs | proprietary vendor licenses |

The broker SDKs (CTP etc.) are Linux-only shared libraries and are only
linked when building the legacy modules with `-DQUANT_BUILD_LEGACY=ON`
(and `-DQUANT_ENABLE_CTP=ON` for CTP). The renovated, portable core does
not depend on any of these.

---

开发所依赖使用的第三方库，包括 YAML-CPP 解析库、SPDLog 日志库、
ConcurrentQueue 并发队列、HP-Socket 通信框架等基础库，以及 CTP、REM、YD、
OES、XTP 等期货、证券柜台 API。各库均保留其原始许可证。
