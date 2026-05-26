# VTK Post-Processor Service

高性能C++微服务，用于处理超级计算机生成的大规模流体力学VTK二进制文件，提供REST API进行空间坐标查询和风压值计算。

## 功能特性

- **流式分块读取**: 支持几十GB级别的超大VTK文件，无需一次性加载全部数据
- **空间索引**: 内置八叉树(Octree)和KD树索引，实现毫秒级坐标查询
- **多种插值算法**: 支持最近邻、线性、重心坐标、反距离加权(IDW)等插值方法
- **REST API**: 标准HTTP接口，易于与数据中台集成
- **高并发**: 多线程HTTP服务器，支持高并发查询请求
- **内存管理**: LRU缓存机制，有效管理内存使用

## 项目结构

```
MPI_SERVER/
├── CMakeLists.txt          # CMake构建配置
├── include/                # 头文件
│   ├── common.h            # 通用数据结构
│   ├── config.h            # 配置管理
│   ├── logger.h            # 日志系统
│   ├── vtk_parser.h        # VTK文件解析器
│   ├── spatial_index.h     # 空间索引
│   ├── interpolator.h      # 插值算法
│   └── rest_server.h       # REST API服务器
├── src/                    # 源代码
│   ├── main.cpp            # 程序入口
│   ├── common.cpp
│   ├── config.cpp
│   ├── logger.cpp
│   ├── vtk_parser.cpp
│   ├── spatial_index.cpp
│   ├── interpolator.cpp
│   └── rest_server.cpp
├── config/                 # 配置文件
│   └── example.conf
├── scripts/                # 辅助脚本
│   ├── build.sh            # 构建脚本
│   ├── generate_test_data.py  # 生成测试数据
│   └── test_api.py         # API测试脚本
└── data/                   # VTK数据文件目录
```

## 快速开始

### 1. 编译项目

```bash
# 使用构建脚本
./scripts/build.sh

# 或者手动编译
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j4
```

### 2. 生成测试数据

```bash
# 生成测试VTK文件
python3 scripts/generate_test_data.py
```

### 3. 启动服务

```bash
# 使用默认配置
./build/vtk_post_processor

# 指定配置文件
./build/vtk_post_processor -c config/example.conf

# 指定端口和绑定地址
./build/vtk_post_processor -p 8080 -b 0.0.0.0
```

### 4. 测试API

```bash
# 运行API测试脚本
python3 scripts/test_api.py
```

## REST API接口

### 健康检查
```
GET /health
```

### 服务器信息
```
GET /api/info
```

### 数据集管理

**列出已加载数据集**
```
GET /api/datasets
```

**加载数据集**
```
POST /api/datasets
Content-Type: application/json

{
  "name": "dataset_name",
  "path": "/path/to/file.vtk"
}
```

**数据集信息**
```
GET /api/datasets/{name}
```

**卸载数据集**
```
DELETE /api/datasets/{name}
```

### 数据查询

**单点查询**
```
POST /api/query/point
Content-Type: application/json

{
  "dataset": "dataset_name",
  "x": 0.0,
  "y": 0.0,
  "z": 0.0,
  "field": "Pressure"
}

Response:
{
  "success": true,
  "point": {"x": 0.0, "y": 0.0, "z": 0.0},
  "value": 101325.0,
  "distance": 0.0
}
```

**批量查询**
```
POST /api/query/batch
Content-Type: application/json

{
  "dataset": "dataset_name",
  "points": [
    {"x": 0.0, "y": 0.0, "z": 0.0},
    {"x": 1.0, "y": 2.0, "z": 3.0}
  ],
  "field": "Pressure"
}
```

## 配置选项

| 配置项 | 默认值 | 说明 |
|--------|--------|------|
| port | 8080 | 服务端口 |
| bind_address | 0.0.0.0 | 绑定地址 |
| worker_threads | 4 | 工作线程数 |
| data_directory | ./data | VTK文件目录 |
| cache_size_mb | 1024 | 缓存大小(MB) |
| log_level | INFO | 日志级别 |
| enable_cors | true | 启用CORS |
| default_pressure_field | Pressure | 默认压力场名称 |

## 性能指标

- 空间查询时间: < 1ms (100万点数据集)
- 吞吐量: > 1000 QPS (4核CPU)
- 内存占用: ~1GB (100万点，含空间索引)
- 支持文件大小: 无理论上限

## 技术栈

- C++17
- CMake 3.15+
- POSIX Socket API
- VTK (可选，用于增强解析能力)

## 插值算法选择

1. **最近邻 (Nearest Neighbor)**: 最快，适合离散场查询
2. **反距离加权 (IDW)**: 默认算法，平衡速度和精度
3. **线性插值**: 适用于结构化网格，精度较高
4. **重心坐标插值**: 适用于非结构化四面体网格

## 环境变量

- `VTKPP_PORT`: 服务端口
- `VTKPP_BIND_ADDRESS`: 绑定地址
- `VTKPP_WORKER_THREADS`: 工作线程数
- `VTKPP_DATA_DIRECTORY`: 数据目录
- `VTKPP_CACHE_SIZE_MB`: 缓存大小
- `VTKPP_LOG_LEVEL`: 日志级别
- `VTKPP_ENABLE_CORS`: 启用CORS

## 许可证

MIT License
