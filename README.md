# ESP32-S3 电子桌牌系统

本项目是一个基于 **ESP32-S3、400×300 电子墨水屏和 Python Flask HTTP 服务器**实现的智能电子桌牌系统。

系统通过 Wi-Fi 与电脑端 Flask 服务器通信，从服务器获取姓名、单位、课程、日程等信息，并显示在电子墨水屏上。同时，项目加入了按键控制、电池电压采集、网络时间同步和低功耗管理等功能。

本项目主要用于厦门大学本科课程设计。

---

## 一、项目功能

当前系统主要实现以下功能：

- 400×300 电子墨水屏显示
- 姓名和单位电子桌牌
- 今日课程信息显示
- 今日日程信息显示
- 日期和时间显示
- Wi-Fi 网络连接
- NTP 网络时间同步
- Flask HTTP 服务器
- 网页端修改显示内容
- ESP32 定时请求服务器数据
- 中文内容转 Bitmap 显示
- 按键切换显示页面
- 电池电压 ADC 采集
- 电量分级处理
- 低功耗休眠与按键唤醒

---

## 二、系统组成

整个系统由两个部分组成：

### 1. ESP32-S3 客户端

ESP32-S3 负责：

- 驱动 400×300 电子墨水屏
- 连接 Wi-Fi
- 同步网络时间
- 请求 Flask 服务器数据
- 下载并显示 Bitmap 图片
- 采集电池电压
- 检测按键操作
- 执行低功耗控制

### 2. Python Flask 服务器

Python 服务器负责：

- 提供网页管理界面
- 保存姓名和单位信息
- 保存课程信息
- 保存日程信息
- 生成中文 Bitmap 数据
- 提供 HTTP API 接口
- 接收 ESP32 心跳信息

---

## 三、项目目录

```text
XMU_Course_Design_ESP32_Desk_Card
│
├── desk_card
│   ├── main
│   │   ├── main.c / main.cpp
│   │   ├── wifi_manager.c / wifi_manager.cpp
│   │   ├── network_manager.c / network_manager.cpp
│   │   ├── ntp_manager.c / ntp_manager.cpp
│   │   ├── power_manager.c / power_manager.cpp
│   │   └── 其他功能文件
│   │
│   ├── components
│   ├── managed_components
│   ├── CMakeLists.txt
│   ├── partitions.csv
│   └── sdkconfig
│
├── esp_server
│   └── pythonProject
│       ├── app.py
│       ├── bitmap_generator.py
│       ├── data.json
│       ├── fonts
│       │   └── STXINWEI.TTF
│       └── templates
│           ├── index.html
│           ├── desk.html
│           ├── course.html
│           └── schedule.html
│
├── .gitignore
└── README.md
```

部分文件名可能会随着工程版本调整，但总体结构保持一致。

---

## 四、硬件说明

### 主控制器

```text
ESP32-S3
```

### 显示屏

```text
400 × 300 电子墨水屏
```

电子墨水屏在断电后仍然可以保持画面，适合电子桌牌、课程表和日程显示等低刷新率应用。

### 其他硬件

- 页面切换按键
- 电源控制按键
- 电池电压采集电路
- ADC 分压电路
- Wi-Fi 网络
- USB 串口下载接口

---

## 五、开发环境

### ESP32 开发环境

- ESP-IDF 6.x
- ESP32-S3
- C / C++
- CMake
- Windows PowerShell
- Cursor 或 Visual Studio Code

查看 ESP-IDF 版本：

```bash
idf.py --version
```

设置目标芯片：

```bash
idf.py set-target esp32s3
```

编译工程：

```bash
idf.py build
```

烧录程序：

```bash
idf.py flash
```

打开串口监视器：

```bash
idf.py monitor
```

也可以执行：

```bash
idf.py flash monitor
```

退出串口监视器：

```text
Ctrl + ]
```

---

## 六、Python 环境

建议使用 Python 3.10 或更高版本。

进入服务器目录：

```powershell
cd esp_server\pythonProject
```

安装依赖：

```powershell
pip install flask pillow
```

其中：

- `Flask` 用于运行 HTTP 服务器
- `Pillow` 用于生成中文 Bitmap 图片

启动服务器：

```powershell
python app.py
```

正常启动后，终端一般会显示：

```text
Running on http://127.0.0.1:5000
Running on http://192.168.x.x:5000
```

浏览器访问：

```text
http://127.0.0.1:5000
```

或者使用电脑的局域网 IP：

```text
http://192.168.x.x:5000
```

---

# 七、网络配置修改

使用本项目时，需要修改两类网络参数：

1. ESP32 需要连接的 Wi-Fi 名称和密码
2. ESP32 请求的 Flask 服务器地址

---

## 7.1 修改 Wi-Fi 名称和密码

首先在 Cursor 或 VS Code 中打开：

```text
desk_card
```

然后使用全局搜索：

```text
Ctrl + Shift + F
```

搜索：

```text
WIFI_SSID
```

通常可以找到类似代码：

```c
#define WIFI_SSID "Your_WiFi_Name"
#define WIFI_PASSWORD "Your_WiFi_Password"
```

或者：

```c
#define WIFI_SSID "ssid"
#define WIFI_PASS "password"
```

将其修改为实际 Wi-Fi 信息。

例如：

```c
#define WIFI_SSID "MyHomeWiFi"
#define WIFI_PASSWORD "12345678"
```

部分代码可能使用变量形式：

```c
static const char *WIFI_SSID = "MyHomeWiFi";
static const char *WIFI_PASSWORD = "12345678";
```

修改方法相同。

### 注意事项

ESP32-S3 一般连接的是：

```text
2.4 GHz Wi-Fi
```

如果路由器同时提供 2.4 GHz 和 5 GHz 网络，请确保 ESP32 使用可用的 2.4 GHz 网络。

不要把自己的真实 Wi-Fi 密码直接上传到公开 GitHub 仓库。

上传前可以改回：

```c
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
```

---

## 7.2 查看电脑局域网 IP

Flask 服务器运行在电脑上，因此 ESP32 必须知道电脑的局域网 IP。

在 Windows PowerShell 中输入：

```powershell
ipconfig
```

找到当前正在使用的网络适配器。

如果使用无线网络，通常查看：

```text
无线局域网适配器 WLAN
```

找到：

```text
IPv4 地址
```

例如：

```text
IPv4 地址 . . . . . . . . . . . : 192.168.1.105
```

那么电脑的局域网 IP 就是：

```text
192.168.1.105
```

---

## 7.3 修改 ESP32 的 HTTP 服务器地址

在 Cursor 或 VS Code 中按：

```text
Ctrl + Shift + F
```

可以搜索以下任意内容：

```text
SERVER_URL
```

```text
SERVER_IP
```

```text
BASE_URL
```

```text
http://
```

或者直接搜索旧的 IP 地址，例如：

```text
192.168.
```

通常会找到类似代码：

```c
#define SERVER_URL "http://192.168.1.100:5000"
```

将地址修改为电脑当前的 IPv4 地址。

例如电脑 IP 是：

```text
192.168.1.105
```

则修改为：

```c
#define SERVER_URL "http://192.168.1.105:5000"
```

如果代码把每个接口地址分别写出，可能会看到：

```c
#define DISPLAY_URL "http://192.168.1.105:5000/api/display"
#define BITMAP_URL "http://192.168.1.105:5000/api/bitmap"
#define HEARTBEAT_URL "http://192.168.1.105:5000/api/heartbeat"
```

这几个地址中的 IP 都应修改为运行 Flask 服务器的电脑 IP。

例如：

```c
#define DISPLAY_URL "http://192.168.1.105:5000/api/display"
#define BITMAP_URL "http://192.168.1.105:5000/api/bitmap"
#define HEARTBEAT_URL "http://192.168.1.105:5000/api/heartbeat"
```

如果服务器端口不是 `5000`，还需要同时修改端口号。

---

## 7.4 Flask 服务器监听地址

打开：

```text
esp_server/pythonProject/app.py
```

在文件末尾通常可以看到：

```python
if __name__ == "__main__":
    app.run()
```

建议修改为：

```python
if __name__ == "__main__":
    app.run(
        host="0.0.0.0",
        port=5000,
        debug=True
    )
```

其中：

```python
host="0.0.0.0"
```

表示允许同一局域网中的 ESP32 访问 Flask 服务器。

```python
port=5000
```

表示服务器使用 5000 端口。

开发阶段可以使用：

```python
debug=True
```

正式运行时可以改为：

```python
debug=False
```

---

## 7.5 网络连接要求

电脑和 ESP32 必须连接到同一个局域网。

例如：

```text
电脑：
192.168.1.105

ESP32：
192.168.1.108
```

这两个地址的前三段相同：

```text
192.168.1
```

通常说明它们位于同一个局域网。

正确连接关系：

```text
ESP32-S3
    │
    │ Wi-Fi
    ▼
无线路由器
    ▲
    │ Wi-Fi
    │
运行 Flask 的电脑
```

---

## 7.6 Windows 防火墙设置

第一次运行 Flask 时，Windows 可能弹出防火墙提示。

建议允许：

```text
专用网络
```

如果没有允许，ESP32 可能无法访问电脑的 5000 端口。

如果浏览器可以访问：

```text
http://127.0.0.1:5000
```

但是其他设备无法访问：

```text
http://电脑IP:5000
```

通常需要检查：

- Flask 是否使用 `host="0.0.0.0"`
- Windows 防火墙是否允许 Python
- ESP32 和电脑是否连接同一个 Wi-Fi
- 服务器 IP 是否填写正确
- 5000 端口是否被其他程序占用

---

## 7.7 网络配置示例

假设：

```text
Wi-Fi 名称：XMU-WIFI
Wi-Fi 密码：12345678
电脑 IPv4：192.168.31.50
Flask 端口：5000
```

ESP32 的 Wi-Fi 配置应为：

```c
#define WIFI_SSID "XMU-WIFI"
#define WIFI_PASSWORD "12345678"
```

服务器基础地址应为：

```c
#define SERVER_URL "http://192.168.31.50:5000"
```

接口地址可以设置为：

```c
#define DISPLAY_URL "http://192.168.31.50:5000/api/display"
#define BITMAP_URL "http://192.168.31.50:5000/api/bitmap"
#define HEARTBEAT_URL "http://192.168.31.50:5000/api/heartbeat"
```

Flask 启动代码应为：

```python
if __name__ == "__main__":
    app.run(
        host="0.0.0.0",
        port=5000,
        debug=True
    )
```

---

# 八、服务器接口

服务器主要包含以下接口：

| 接口 | 功能 |
|---|---|
| `/` | 网页管理首页 |
| `/save` | 保存网页数据 |
| `/preview` | 生成预览内容 |
| `/api/display` | ESP32 获取显示数据 |
| `/api/bitmap` | ESP32 获取 Bitmap 数据 |
| `/api/heartbeat` | ESP32 发送心跳 |
| `/output/<file>` | 获取生成的文件 |

实际接口以当前 `app.py` 中的路由定义为准。

可以在 `app.py` 中搜索：

```python
@app.route
```

查看当前服务器支持的全部接口。

---

# 九、启动步骤

## 第一步：修改网络配置

修改 ESP32 中的：

```text
Wi-Fi 名称
Wi-Fi 密码
Flask 服务器 IP
Flask 服务器端口
```

---

## 第二步：启动 Flask 服务器

进入服务器目录：

```powershell
cd esp_server\pythonProject
```

运行：

```powershell
python app.py
```

保持该终端窗口运行，不要关闭。

---

## 第三步：测试网页

在电脑浏览器访问：

```text
http://127.0.0.1:5000
```

也可以访问：

```text
http://电脑IPv4地址:5000
```

例如：

```text
http://192.168.1.105:5000
```

---

## 第四步：编译 ESP32 程序

进入 ESP32 工程目录：

```powershell
cd desk_card
```

编译：

```powershell
idf.py build
```

---

## 第五步：烧录并查看串口

```powershell
idf.py flash monitor
```

如果使用指定串口，例如 `COM6`：

```powershell
idf.py -p COM6 flash monitor
```

ESP32 启动后应依次完成：

1. 硬件初始化
2. 电子墨水屏初始化
3. Wi-Fi 连接
4. NTP 时间同步
5. 请求 Flask 服务器
6. 更新电子墨水屏内容
7. 进入低功耗状态

---

# 十、显示页面

系统可以根据按键切换不同页面。

当前主要页面包括：

| 页面 | 显示内容 |
|---|---|
| 电子桌牌 | 姓名、单位等信息 |
| 日历页面 | 日期、星期、天气和时间 |
| 今日课程 | 课程名称、时间和教室 |
| 今日日程 | 日程内容和完成状态 |

所有页面均针对：

```text
400 × 300
```

电子墨水屏进行布局。

---

# 十一、Bitmap 生成

由于电子墨水屏显示中文时需要对应的点阵数据，服务器使用 Python 和 Pillow 生成 Bitmap。

主要文件：

```text
esp_server/pythonProject/bitmap_generator.py
```

字体文件：

```text
esp_server/pythonProject/fonts/STXINWEI.TTF
```

生成内容时需要确保字体文件存在，否则可能出现：

```text
OSError: cannot open resource
```

如果出现该错误，请检查：

- 字体文件是否存在
- 字体文件路径是否正确
- `bitmap_generator.py` 中的路径是否正确
- Python 工作目录是否正确

屏幕画布尺寸应设置为：

```python
WIDTH = 400
HEIGHT = 300
```

例如：

```python
from PIL import Image

WIDTH = 400
HEIGHT = 300

image = Image.new(
    "1",
    (WIDTH, HEIGHT),
    1
)
```

其中：

- `"1"` 表示黑白二值图像
- `400` 表示屏幕宽度
- `300` 表示屏幕高度
- `1` 表示白色背景

---

# 十二、数据文件

网页端保存的数据通常存放在：

```text
esp_server/pythonProject/data.json
```

数据可能包括：

```json
{
    "person": {
        "name": "张三",
        "organization": "厦门大学"
    },
    "weather": {
        "city": "厦门",
        "text": "晴",
        "temperature": "28"
    },
    "course": [],
    "schedule": []
}
```

具体字段以当前服务器代码为准。

---

# 十三、电池电压采集

系统通过 ESP32-S3 ADC 采集电池电压。

当前设计中：

```text
ADC_BAT：GPIO1
ADC_CTRL：GPIO2
```

其中：

- GPIO1 用于 ADC 电压采集
- GPIO2 用于控制电池采样电路
- GPIO2 输出低电平时启用采样
- GPIO2 输出高电平时关闭采样
- 电池输入经过 1/2 分压
- ADC 使用多次采样求平均值

输入电压计算示例：

```c
battery_voltage = adc_voltage * 2;
```

---

# 十四、低功耗设计

系统低功耗状态流程：

```text
WAKEUP_INIT
    ↓
BATTERY_CHECK
    ↓
WIFI_SYNC
    ↓
DISPLAY_REFRESH
    ↓
SLEEP
```

电量可以划分为三个区间：

| 电量 | 处理方式 |
|---|---|
| 高于 30% | 正常联网并更新屏幕 |
| 10%～30% | 减少联网或仅显示本地内容 |
| 低于 10% | 进入低功耗休眠 |

电子墨水屏只在内容发生变化时刷新，因此可以降低系统平均功耗。

---

# 十五、常见问题

## 1. ESP32 无法连接 Wi-Fi

检查：

- Wi-Fi 名称是否正确
- Wi-Fi 密码是否正确
- 是否使用 2.4 GHz Wi-Fi
- 路由器是否开启设备隔离
- ESP32 是否获得 IP 地址

---

## 2. ESP32 无法访问 Flask 服务器

检查：

- Flask 是否正在运行
- Flask 是否配置 `host="0.0.0.0"`
- 电脑和 ESP32 是否在同一局域网
- 服务器 IP 是否填写正确
- Windows 防火墙是否允许 Python
- 端口是否为 5000

不要在 ESP32 中填写：

```text
127.0.0.1
```

因为在 ESP32 中，`127.0.0.1` 表示 ESP32 自己，并不是电脑。

ESP32 应填写电脑的局域网地址，例如：

```text
192.168.1.105
```

---

## 3. 电脑 IP 发生变化

电脑重新连接 Wi-Fi 后，局域网 IP 可能发生变化。

重新执行：

```powershell
ipconfig
```

然后修改 ESP32 中的服务器地址并重新烧录。

也可以在路由器中为电脑设置固定 DHCP 地址，避免 IP 经常变化。

---

## 4. 网页可以打开，但 ESP32 获取不到数据

检查接口是否可以在浏览器中直接访问：

```text
http://电脑IP:5000/api/display
```

例如：

```text
http://192.168.1.105:5000/api/display
```

如果浏览器也无法访问，说明 Flask 路由或防火墙存在问题。

---

## 5. 电子墨水屏不刷新

检查：

- SPI 引脚配置
- BUSY 引脚状态
- RST 引脚状态
- 屏幕驱动型号
- 屏幕分辨率是否为 400×300
- 显示缓冲区大小是否正确
- Bitmap 字节排列方式是否正确

400×300 黑白屏一帧理论数据大小为：

```text
400 × 300 ÷ 8 = 15000 Byte
```

因此显示缓冲区至少需要容纳：

```text
15000 字节
```

如果还包含文件头或额外信息，需要预留更多空间。

---

# 十六、GitHub 使用

修改代码后，可以使用以下命令提交。

查看修改：

```powershell
git status
```

添加修改：

```powershell
git add .
```

提交：

```powershell
git commit -m "Update project"
```

上传 GitHub：

```powershell
git push
```

查看提交记录：

```powershell
git log --oneline
```

---

# 十七、安全说明

公开上传 GitHub 前，请检查以下内容：

- 不要上传真实 Wi-Fi 密码
- 不要上传学校或家庭网络密码
- 不要上传个人访问令牌
- 不要上传服务器密钥
- 不要上传 GitHub Token
- 不要上传包含隐私信息的 `data.json`

建议在代码中使用占位内容：

```c
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"
#define SERVER_URL "http://YOUR_SERVER_IP:5000"
```

---

# 十八、后续改进

后续可以增加以下功能：

- Wi-Fi 配网页面
- NVS 保存网络参数
- 手机端配置服务器地址
- OTA 在线升级
- MQTT 数据通信
- 天气接口
- 校园课程表接口
- 多设备管理
- 云服务器部署
- 局部刷新
- 更完善的电量显示
- 自动休眠与定时唤醒

---

# 十九、作者

```text
GitHub：lili6193
项目：XMU Course Design ESP32 Desk Card
```

本项目用于课程设计与嵌入式系统学习。
