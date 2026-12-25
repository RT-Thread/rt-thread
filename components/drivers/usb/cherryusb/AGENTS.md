# CherryUSB 工作约定

## 查阅资料

使用 CherryUSB 前，先查阅与任务相关的文档、示例和当前版本 API。以下路径相对于 CherryUSB 源码根目录，英文文档位于对应的 `docs/en/` 目录。

- 项目介绍与入门：README、`docs/zh/quick_start/start.rst`。
- Demo：`docs/zh/quick_start/demo.rst`、`docs/zh/demo/`，以及源码中的 `demo/`；结合目标芯片对应的示例工程使用。
- API：`docs/zh/api/api_device.rst`（从机注册及初始化）、`docs/zh/api/api_host.rst`（主机 core/class）、`docs/zh/api/api_port.rst`（端点读写、URB 提交和取消）、`docs/zh/api/api_config.rst`（配置）。
- 移植：`docs/zh/quick_start/transplant.rst`，结合 `port/`、`osal/` 和目标板工程。
- Q&A：`docs/zh/quick_start/q&a.rst`。

API 声明以当前 `core/usbd_core.h`、`core/usbh_core.h`、`common/usb_dc.h`、`common/usb_hc.h` 为准。结合 `usb_config.h` 确认实际控制器、DMA、cache 和 OSAL 配置。

## 代码风格

新增和修改的代码遵循当前 CherryUSB 的格式，以根目录 `.clang-format` 和所在文件的现有代码为准。

- 排版：使用 4 个空格缩进，不使用 Tab；函数定义的左花括号另起一行，`if`、`for`、`while`、`switch` 等控制语句的左花括号放在同行，`else` 使用 `} else {`。控制语句体使用花括号，不将短分支或循环压成一行。
- 空格与换行：关键字与左圆括号之间留空格，函数名与左圆括号之间不留空格；逗号后、赋值及二元运算符两侧留空格；指针星号靠变量名，如 `struct usbh_urb *urb`。续行按现有格式缩进或对齐，不强制按 80/120 列折行（`.clang-format` 的 `ColumnLimit` 为 0）；逻辑段之间保留一个空行，不引入行尾空格。
- 变量命名：局部变量、参数及结构体成员以小写下划线命名，沿用项目已有缩写，如 `busid`、`hport`、`intf`、`ep`、`urb`、`ret`、`buflen`；循环索引可使用 `i`、`j`。全局变量沿用所在模块的命名方式，已有 `g_` 前缀的模块继续使用该前缀，不引入匈牙利命名法或新的驼峰命名。
- 函数命名：使用小写下划线，沿用模块前缀和动作命名，如 `usbd_cdc_acm_init_intf()`、`usbh_hid_set_protocol()`、`usbh_hid_class_alloc()`；内部辅助函数和回调遵循所在文件的现有前缀、`_callback` 或 `_handler` 等习惯，仅在文件内使用的函数声明为 `static`。
- 类型与宏：结构体、枚举及类型别名沿用当前模块的命名方式，不统一改为 `typedef` 或添加 `_t`；宏和枚举常量通常使用大写下划线及模块前缀，配置宏沿用 `CONFIG_USBDEV_`、`CONFIG_USBHOST_` 等现有前缀。USB 协议字段及已有接口保留原有名称，如 `bLength`、`bmRequestType`。
- 修改范围：保持现有 API 名称和相邻代码风格，只格式化本次改动涉及的代码，不对无关代码批量排版或重命名。

## 寄存器定义

- 参考 `port/musb/usb_musb_reg.h`，在 `usb_<ip>_reg.h` 中用 `struct <ip>_regs` 描述寄存器块。按硬件偏移排列成员，注释标明十六进制偏移，保留区用 `reserved<起始偏移>` 补齐。
- 按硬件访问宽度使用 `volatile uint8_t`、`volatile uint16_t`、`volatile uint32_t`。重复的寄存器组用结构体数组，同一地址的不同视图用联合体。不同芯片布局通过条件编译定义同名结构体，共用寄存器保持相同的成员访问方式。
- 成员名使用小写，位宏按 `<IP>_<成员名>_<字段名>` 大写命名。单个位使用 `(1U << n)`，多位字段定义 `_SHIFT` 和 `_MASK`，不使用通用 `FIELD_PREP`、`FIELD_GET` 宏或 C 位域。
- 将控制器基址转换为寄存器结构体指针，直接通过成员读写，避免使用 `HWREG` 一类地址访问宏或手算成员偏移。修改后用 `offsetof` 和 `sizeof` 验证各布局的偏移、访问宽度及数组步长。

## 环境

- MCU、RTOS、单核抢占式调度。
- CherryUSB 线程优先级数值越小，优先级越高。
- 主机枚举线程优先级需要小于其他 USB 应用线程，保持最低优先级，负责枚举和断连处理。
- 主机在断开时，USB 应用线程必须保证退出和不再使用 class 资源，否则用户需要在释放 class 前的 `usbh_xxx_stop` 中增加一些处理
- 主机描述符在枚举时已经检查，class 或者 port 无需检查描述符正确性
