/*
 * Copyright (c) 2024, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "usbh_core.h"
#include "usbh_serial.h"
#include "usbh_hid.h"
#include "usbh_msc.h"

// net class demos use socket api

#ifdef CONFIG_TEST_USBH_SERIAL
#define SERIAL_TEST_LEN (1 * 1024)

#if SERIAL_TEST_LEN >= CONFIG_USBHOST_SERIAL_RX_SIZE
#error SERIAL_TEST_LEN is larger than CONFIG_USBHOST_SERIAL_RX_SIZE, please reduce SERIAL_TEST_LEN or increase CONFIG_USBHOST_SERIAL_RX_SIZE
#endif

volatile uint32_t serial_tx_bytes = 0;
volatile uint32_t serial_rx_bytes = 0;
volatile bool serial_is_opened = false;

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t serial_tx_buffer[SERIAL_TEST_LEN];
uint8_t serial_rx_data[SERIAL_TEST_LEN];

#ifdef CONFIG_TEST_USBH_CDC_SPEED
#define TEST_LEN   (16 * 1024)
#define TEST_COUNT (10240)

USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t serial_speed_buffer[TEST_LEN];
#endif

static void usbh_serial_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    int ret;
    struct usbh_serial *serial;
    bool serial_test_success = false;

    serial = usbh_serial_open("/dev/ttyACM0", USBH_SERIAL_O_RDWR | USBH_SERIAL_O_NONBLOCK);
    if (serial == NULL) {
        serial = usbh_serial_open("/dev/ttyUSB0", USBH_SERIAL_O_RDWR | USBH_SERIAL_O_NONBLOCK);
        if (serial == NULL) {
            USB_LOG_RAW("no serial device found\r\n");
            goto delete;
        }
    }

    struct usbh_serial_termios termios;

    memset(&termios, 0, sizeof(termios));
    termios.baudrate = 115200;
    termios.stopbits = 0;
    termios.parity = 0;
    termios.databits = 8;
    termios.rtscts = false;
    termios.rx_timeout = 0;
    ret = usbh_serial_control(serial, USBH_SERIAL_CMD_SET_ATTR, &termios);
    if (ret < 0) {
        USB_LOG_RAW("set serial attr error, ret:%d\r\n", ret);
        goto delete_with_close;
    }

    /* test with only one buffer, if you have more cdc acm class, modify by yourself */
#ifdef CONFIG_TEST_USBH_CDC_SPEED
    const uint32_t test_len[] = { 512, 1 * 1024, 2 * 1024, 4 * 1024, 8 * 1024, 16 * 1024 };

    memset(serial_speed_buffer, 0xAA, TEST_LEN);

    for (uint8_t j = 0; j < 6; j++) {
        uint32_t start_time = (uint32_t)xTaskGetTickCount();
        for (uint32_t i = 0; i < TEST_COUNT; i++) {
            usbh_serial_write(serial, serial_speed_buffer, test_len[j]);
            if (ret < 0) {
                USB_LOG_RAW("bulk out error,ret:%d\r\n", ret);
                while (1) {
                }
            } else {
            }
        }
        uint32_t time_ms = xTaskGetTickCount() - start_time;
        USB_LOG_RAW("per packet len:%d, out speed:%f MB/S\r\n", (unsigned int)test_len[j], (test_len[j] * TEST_COUNT / 1024 / 1024) * 1000 / ((float)time_ms));
    }
    usbh_serial_close(serial);
    goto delete;
#endif
    memset(serial_tx_buffer, 0xA5, sizeof(serial_tx_buffer));
    USB_LOG_RAW("start serial loopback test, len: %d\r\n", SERIAL_TEST_LEN);

    serial_tx_bytes = 0;
    while (1) {
        ret = usbh_serial_write(serial, serial_tx_buffer, sizeof(serial_tx_buffer));
        if (ret < 0) {
            USB_LOG_RAW("serial write error, ret:%d\r\n", ret);
            goto delete_with_close;
        } else {
            serial_tx_bytes += ret;

            if (serial_tx_bytes == SERIAL_TEST_LEN) {
                USB_LOG_RAW("send over\r\n");
                break;
            }
        }
    }

    volatile uint32_t wait_timeout = 0;
    serial_rx_bytes = 0;
    while (1) {
        ret = usbh_serial_read(serial, &serial_rx_data[serial_rx_bytes], SERIAL_TEST_LEN - serial_rx_bytes);
        if (ret < 0) {
            USB_LOG_RAW("serial read error, ret:%d\r\n", ret);
            goto delete_with_close;
        } else {
            serial_rx_bytes += ret;

            if (serial_rx_bytes == SERIAL_TEST_LEN) {
                USB_LOG_RAW("receive over\r\n");
                for (uint32_t i = 0; i < SERIAL_TEST_LEN; i++) {
                    if (serial_rx_data[i] != 0xa5) {
                        USB_LOG_RAW("serial loopback data error at index %d, data: 0x%02x\r\n", (unsigned int)i, serial_rx_data[i]);
                        goto delete_with_close;
                    }
                }
                serial_test_success = true;
                break;
            }
        }
        wait_timeout++;

        if (wait_timeout > 500) { // 5s
            USB_LOG_RAW("serial read timeout\r\n");
            goto delete_with_close;
        }

        usb_osal_msleep(10);
    }

    // clang-format off
delete_with_close:
    if (serial_test_success) {
        USB_LOG_RAW("serial loopback test success\r\n");
    } else {
        USB_LOG_RAW("serial loopback test failed\r\n");
    }
    usbh_serial_close(serial);
delete:
    usb_osal_thread_delete(NULL);
    // clang-format on
}
#endif

#ifdef CONFIG_TEST_USBH_HID
#define HID_BUFFER_SIZE 1024

static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t hid_buffer[CONFIG_USBHOST_MAX_HID_CLASS][USB_ALIGN_UP(HID_BUFFER_SIZE, CONFIG_USB_ALIGN_SIZE)];

static void usbh_hid_print_report(const struct usbh_hid_report_info *report_info, const uint8_t *buffer, uint16_t nbytes)
{
    struct usbh_hid_mouse_data mouse;
    struct usbh_hid_keyboard_data keyboard;
    bool decoded = false;

    if (report_info && usbh_hid_get_mouse_data(report_info, buffer, nbytes, &mouse) == 0) {
        USB_LOG_RAW("Mouse b:%x x:%d y:%d w:%d\r\n",
                    (unsigned int)mouse.buttons, (int)mouse.x, (int)mouse.y, (int)mouse.wheel);
        decoded = true;
    }
    if (report_info && usbh_hid_get_keyboard_data(report_info, buffer, nbytes, &keyboard) == 0) {
        char buf[64];
        int n = snprintf(buf, sizeof(buf), "Keyboard m:%02x k:", keyboard.modifiers);
        for (uint16_t u = 0; u < sizeof(keyboard.keys) * 8; u++) {
            if (keyboard.keys[u >> 3] & (1U << (u & 7)))
                n += snprintf(buf + n, sizeof(buf) - n, " %02x", u);
        }
        if (keyboard.rollover)
            snprintf(buf + n, sizeof(buf) - n, " RO");
        USB_LOG_RAW("%s\r\n", buf);

        decoded = true;
    }
    if (!decoded) {
        for (int i = 0; i < nbytes; i++) {
            USB_LOG_RAW("0x%02x ", buffer[i]);
        }
        USB_LOG_RAW("nbytes:%u\r\n", (unsigned int)nbytes);
    }
}

static void usbh_hid_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    struct usbh_hid *hid_class = (struct usbh_hid *)CONFIG_USB_OSAL_THREAD_GET_ARGV;
    struct usbh_urb *urb = &hid_class->intin_urb;
    usb_osal_sem_t stopped = hid_class->user_data;
    struct usbh_hid_report_info *report_info = NULL;
    uint8_t *buffer = hid_buffer[hid_class->minor];
    uint16_t packet_size = USB_GET_MAXPACKETSIZE(hid_class->intin->ep_desc.wMaxPacketSize);
    int ret;

    /* Reuse the DMA buffer after parsing the report descriptor. */
    if (hid_class->report_size && hid_class->report_size <= HID_BUFFER_SIZE) {
        ret = usbh_hid_get_report_descriptor(hid_class, buffer, hid_class->report_size);
        if (ret != hid_class->report_size ||
            usbh_hid_parse_report_descriptor(buffer, hid_class->report_size, &report_info) < 0) {
            USB_LOG_WRN("HID report descriptor unavailable, showing raw reports\r\n");
        }
    } else {
        USB_LOG_WRN("Unsupported HID report descriptor size: %u, showing raw reports\r\n",
                    (unsigned int)hid_class->report_size);
    }

    while (hid_class->hport->connected) {
        usbh_int_urb_fill(urb, hid_class->hport, hid_class->intin, buffer,
                          packet_size, 0xffffffff, NULL, NULL);
        ret = usbh_submit_urb(urb);
        if (ret < 0) {
            USB_LOG_ERR("int transfer error: %d\r\n", ret);
            break;
        }
        if (urb->actual_length) {
            usbh_hid_print_report(report_info, buffer, urb->actual_length);
        }
    }

    usbh_hid_free_report(report_info);
    usb_osal_sem_give(stopped);
    usb_osal_thread_delete(NULL);
}
#endif

#if defined(CONFIG_TEST_USBH_MSC_FATFS) || defined(CONFIG_TEST_USBH_MSC_FATFS_SPEED)
#define MSC_TEST_FATFS
#include "ff.h"
#endif

#if defined(CONFIG_TEST_USBH_MSC_SPEED) || defined(CONFIG_TEST_USBH_MSC_FATFS_SPEED)
#define MSC_TEST_SPEED
#include "FreeRTOS.h"
#include "task.h"

#define MSC_SPEED_BUFFER_SIZE (64U * 1024U)
#define MSC_SPEED_TEST_SIZE   (64U * 1024U * 1024U)

static void usbh_msc_print_speed(const char *cmd, uint32_t bytes, uint32_t ticks)
{
    uint32_t speed;

    if (!ticks) {
        USB_LOG_RAW("MSC %s: elapsed time below one tick\r\n", cmd);
        return;
    }

    speed = (uint64_t)bytes * configTICK_RATE_HZ * 100 / ticks / (1024U * 1024U);
    USB_LOG_RAW("MSC %s: %u.%02u MiB/s\r\n", cmd, (unsigned int)(speed / 100), (unsigned int)(speed % 100));
}
#endif

#if defined(CONFIG_TEST_USBH_MSC) || defined(MSC_TEST_SPEED) || defined(MSC_TEST_FATFS)
#ifdef MSC_TEST_FATFS
/* The FatFS disk adapter maps drive 2 to /dev/sda. */
static USB_NOCACHE_RAM_SECTION FATFS fs;
static USB_NOCACHE_RAM_SECTION FIL fnew;

#ifdef MSC_TEST_SPEED
#if FF_USE_LFN
#define MSC_TEST_FILE "2:cherryusb_msc_test.bin"
#else
#define MSC_TEST_FILE "2:msc_test.bin"
#endif

#define MSC_FILE_SIZE MSC_SPEED_TEST_SIZE
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t msc_speed_buffer[MSC_SPEED_BUFFER_SIZE];
#else
#define MSC_TEST_FILE "2:test.txt"
static const char msc_test_data[] = "cherryusb fatfs demo...\r\n";
#define MSC_FILE_SIZE ((sizeof(msc_test_data) - 1U) * 100U)
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t msc_speed_buffer[MSC_FILE_SIZE];
#endif

static int usbh_msc_fatfs_transfer(bool write, UINT size)
{
    UINT actual = 0;
    FRESULT res;

    if (write) {
        res = f_write(&fnew, msc_speed_buffer, size, &actual);
    } else {
        res = f_read(&fnew, msc_speed_buffer, size, &actual);
    }
    if (res != FR_OK || actual != size) {
        USB_LOG_ERR("FatFS %s failed, res %d, bytes %u/%u\r\n", write ? "write" : "read", res, actual, size);
        return -1;
    }
    return 0;
}

#ifdef MSC_TEST_SPEED
static int usbh_msc_speed_test(bool write)
{
    uint32_t ticks = 0;
    TickType_t start;

    for (uint32_t done = 0; done < MSC_FILE_SIZE;) {
        UINT size = MIN(MSC_FILE_SIZE - done, sizeof(msc_speed_buffer));

        start = xTaskGetTickCount();
        if (usbh_msc_fatfs_transfer(write, size) < 0) {
            return -1;
        }
        ticks += (TickType_t)(xTaskGetTickCount() - start);
        done += size;
    }

    if (write) {
        start = xTaskGetTickCount();
        if (f_sync(&fnew) != FR_OK) {
            USB_LOG_ERR("FatFS sync failed\r\n");
            return -1;
        }
        ticks += (TickType_t)(xTaskGetTickCount() - start);
    }
    usbh_msc_print_speed(write ? "FatFS write" : "FatFS read", MSC_FILE_SIZE, ticks);
    return 0;
}
#endif

int usb_msc_fatfs_test(void)
{
    FRESULT res;
    int ret = -1;

#ifdef MSC_TEST_SPEED
    for (uint32_t i = 0; i < sizeof(msc_speed_buffer); i++) {
        msc_speed_buffer[i] = (uint8_t)i;
    }
#else
    for (uint32_t i = 0; i < sizeof(msc_speed_buffer); i += sizeof(msc_test_data) - 1) {
        memcpy(&msc_speed_buffer[i], msc_test_data, sizeof(msc_test_data) - 1);
    }
#endif

    res = f_mount(&fs, "2:", 1);
    if (res != FR_OK) {
        USB_LOG_ERR("FatFS mount failed, res %d\r\n", res);
        goto unmount;
    }

    for (unsigned i = 0; i < 2; i++) {
        bool write = i == 0;

        res = f_open(&fnew, MSC_TEST_FILE, write ? (FA_CREATE_ALWAYS | FA_WRITE) : (FA_OPEN_EXISTING | FA_READ));
        if (res != FR_OK) {
            USB_LOG_ERR("FatFS open failed, res %d\r\n", res);
            ret = -1;
            break;
        }
#ifdef MSC_TEST_SPEED
        ret = usbh_msc_speed_test(write);
#else
        ret = usbh_msc_fatfs_transfer(write, MSC_FILE_SIZE);
#endif
        res = f_close(&fnew);
        if (res != FR_OK) {
            USB_LOG_ERR("FatFS close failed, res %d\r\n", res);
            ret = -1;
        }
        if (ret < 0) {
            break;
        }
#ifndef MSC_TEST_SPEED
        USB_LOG_RAW("FatFS %s success, %u bytes\r\n", write ? "write" : "read", (unsigned int)MSC_FILE_SIZE);
#endif
    }

unmount:
    f_mount(NULL, "2:", 0);
    return ret;
}
#elif defined(MSC_TEST_SPEED)
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t msc_speed_buffer[CONFIG_USBHOST_MAX_MSC_CLASS][MSC_SPEED_BUFFER_SIZE];

static void usbh_msc_speed_test(struct usbh_msc *msc_class)
{
    /* Use an unmounted test disk. Write back the data just read from each LBA. */
    uint8_t *buffer = msc_speed_buffer[msc_class->sdchar - 'a'];
    uint32_t blocksize = msc_class->blocksize;
    uint32_t lba = (1024U * 1024U) / blocksize;
    uint32_t read_ticks = 0;
    uint32_t write_ticks = 0;
    uint32_t blocks;
    int ret;

    if (msc_class->blocknum <= lba) {
        USB_LOG_ERR("MSC disk too small for speed test\r\n");
        return;
    }
    blocks = MIN(msc_class->blocknum - lba, MSC_SPEED_TEST_SIZE / blocksize);
    USB_LOG_RAW("MSC sd%c: LBA %u, %u blocks x %u bytes, %u KiB per command\r\n",
                msc_class->sdchar, (unsigned int)lba, (unsigned int)blocks, (unsigned int)blocksize,
                (unsigned int)(MSC_SPEED_BUFFER_SIZE / 1024));

    for (uint32_t i = 0; i < blocks;) {
        uint32_t count = MIN(blocks - i, MSC_SPEED_BUFFER_SIZE / blocksize);
        TickType_t start = xTaskGetTickCount();

        ret = usbh_msc_scsi_read10(msc_class, lba + i, buffer, count);
        read_ticks += (TickType_t)(xTaskGetTickCount() - start);
        if (ret < 0) {
            USB_LOG_ERR("MSC READ10 failed at LBA %u, ret %d\r\n", (unsigned int)(lba + i), ret);
            return;
        }

        start = xTaskGetTickCount();
        ret = usbh_msc_scsi_write10(msc_class, lba + i, buffer, count);
        write_ticks += (TickType_t)(xTaskGetTickCount() - start);
        if (ret < 0) {
            USB_LOG_ERR("MSC WRITE10 failed at LBA %u, ret %d\r\n", (unsigned int)(lba + i), ret);
            return;
        }
        i += count;
    }

    usbh_msc_print_speed("READ10", blocks * blocksize, read_ticks);
    usbh_msc_print_speed("WRITE10", blocks * blocksize, write_ticks);
}
#else
static USB_NOCACHE_RAM_SECTION USB_MEM_ALIGNX uint8_t partition_table[4096];

static void usbh_msc_read_partition(struct usbh_msc *msc_class)
{
    int ret = usbh_msc_scsi_read10(msc_class, 0, partition_table, 1);

    if (ret < 0) {
        USB_LOG_ERR("scsi_read10 error, ret %d\r\n", ret);
        return;
    }
    for (uint32_t i = 0; i < 512; i++) {
        if (i % 16 == 0) {
            USB_LOG_RAW("\r\n");
        }
        USB_LOG_RAW("%02x ", partition_table[i]);
    }
    USB_LOG_RAW("\r\n");
}
#endif

static void usbh_msc_thread(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
    struct usbh_msc *msc_class = (struct usbh_msc *)CONFIG_USB_OSAL_THREAD_GET_ARGV;

#ifdef MSC_TEST_FATFS
    usb_msc_fatfs_test();
#else
    int ret = usbh_msc_scsi_init(msc_class);

    if (ret < 0) {
        USB_LOG_ERR("scsi_init error, ret %d\r\n", ret);
    } else {
#ifdef MSC_TEST_SPEED
        usbh_msc_speed_test(msc_class);
#else
        usbh_msc_read_partition(msc_class);
#endif
    }
#endif
    usb_osal_sem_give(msc_class->user_data);
    usb_osal_thread_delete(NULL);
}
#endif

#ifdef CONFIG_TEST_USBH_SERIAL
void usbh_serial_run(struct usbh_serial *serial)
{
    if (serial_is_opened) {
        return;
    }
    serial_is_opened = true;
    usb_osal_thread_create("usbh_serial", 2048, CONFIG_USBHOST_PSC_PRIO - 1, usbh_serial_thread, serial);
}

void usbh_serial_stop(struct usbh_serial *serial)
{
    serial_is_opened = false;
}
#endif

#ifdef CONFIG_TEST_USBH_HID
void usbh_hid_run(struct usbh_hid *hid_class)
{
    usb_osal_sem_t stopped;
    uint16_t packet_size;

    if (!hid_class->intin) {
        return;
    }
    packet_size = USB_GET_MAXPACKETSIZE(hid_class->intin->ep_desc.wMaxPacketSize);
    if (!packet_size || packet_size > HID_BUFFER_SIZE) {
        return;
    }

    stopped = usb_osal_sem_create(0);
    if (!stopped) {
        return;
    }
    hid_class->user_data = stopped;
    if (!usb_osal_thread_create("usbh_hid", 2048, CONFIG_USBHOST_PSC_PRIO - 1, usbh_hid_thread, hid_class)) {
        hid_class->user_data = NULL;
        usb_osal_sem_delete(stopped);
    }
}

void usbh_hid_stop(struct usbh_hid *hid_class)
{
    usb_osal_sem_t stopped = hid_class->user_data;

    if (stopped) {
        usb_osal_sem_take(stopped, USB_OSAL_WAITING_FOREVER);
        usb_osal_sem_delete(stopped);
        hid_class->user_data = NULL;
    }
}
#endif

#if defined(CONFIG_TEST_USBH_MSC) || defined(MSC_TEST_SPEED) || defined(MSC_TEST_FATFS)
void usbh_msc_run(struct usbh_msc *msc_class)
{
#ifdef MSC_TEST_FATFS
    if (msc_class->sdchar != 'a') {
        return;
    }
#endif
    msc_class->user_data = usb_osal_sem_create(0);
    if (!msc_class->user_data) {
        return;
    }
    if (!usb_osal_thread_create("usbh_msc", 2048, CONFIG_USBHOST_PSC_PRIO - 1, usbh_msc_thread, msc_class)) {
        usb_osal_sem_delete(msc_class->user_data);
        msc_class->user_data = NULL;
    }
}

void usbh_msc_stop(struct usbh_msc *msc_class)
{
    if (msc_class->user_data) {
        usb_osal_sem_take(msc_class->user_data, USB_OSAL_WAITING_FOREVER);
        usb_osal_sem_delete(msc_class->user_data);
        msc_class->user_data = NULL;
    }
}
#endif

#if 0
#include "usbh_aoa.h"

static struct aoa_string_info deviceinfo = {
    .acc_manufacturer = "CherryUSB",
    .acc_model = "CherryUSB",
    .acc_description = "Android Open Accessory CherryUSB",
    .acc_version = "1.0",
    .acc_uri = "http://developer.android.com/tools/adk/index.html",
    .acc_serial = "CherryUSB"
};

int aoa_switch(int argc, char **argv)
{
    struct usbh_hubport *hport = usbh_find_hubport(0, 1, 1);

    usbh_aoa_switch(hport, &deviceinfo);
    return 0;
}

SHELL_CMD_EXPORT_ALIAS(aoa_switch, aoa_switch, aoa_switch);
#endif

#ifdef CONFIG_TEST_USBH_LIBUSB
#include "libusb.h"

#define LIBUSB_DEMO_TIMEOUT        1000
#define LIBUSB_DEMO_BULK_LEN       512
#define LIBUSB_DEMO_BULK_COUNT     5
#define LIBUSB_DEMO_TRANSFER_COUNT (2 * LIBUSB_DEMO_BULK_COUNT)

static USB_MEM_ALIGNX uint8_t g_libusb_demo_buffer[LIBUSB_DEMO_TRANSFER_COUNT][USB_ALIGN_UP(LIBUSB_DEMO_BULK_LEN, CONFIG_USB_ALIGN_SIZE)];

static void usbh_libusb_demo_config(libusb_device *dev, uint8_t config_count)
{
    struct libusb_config_descriptor *config;
    const struct libusb_interface *intf;
    const struct libusb_interface_descriptor *alt;
    const struct libusb_endpoint_descriptor *ep;
    int ret;

    for (uint8_t i = 0; i < config_count; i++) {
        ret = libusb_get_config_descriptor(dev, i, &config);
        if (ret == LIBUSB_ERROR_NOT_FOUND) {
            continue;
        }
        if (ret < 0) {
            USB_LOG_RAW("  config descriptor error: %d\r\n", ret);
            return;
        }

        USB_LOG_RAW("  config[%u]: value %u, %u interfaces, total length %u, attributes %02x, max power %u\r\n",
                    i, config->bConfigurationValue, config->bNumInterfaces, config->wTotalLength, config->bmAttributes, config->MaxPower);
        for (uint8_t j = 0; j < config->bNumInterfaces; j++) {
            intf = &config->interface[j];
            for (int k = 0; k < intf->num_altsetting; k++) {
                alt = &intf->altsetting[k];
                USB_LOG_RAW("    interface %u alt %u: class %02x/%02x/%02x, %u endpoints\r\n",
                            alt->bInterfaceNumber, alt->bAlternateSetting, alt->bInterfaceClass,
                            alt->bInterfaceSubClass, alt->bInterfaceProtocol, alt->bNumEndpoints);
                for (uint8_t n = 0; n < alt->bNumEndpoints; n++) {
                    ep = &alt->endpoint[n];
                    USB_LOG_RAW("      endpoint %02x: attributes %02x, max packet %u, interval %u\r\n",
                                ep->bEndpointAddress, ep->bmAttributes, ep->wMaxPacketSize, ep->bInterval);
                }
            }
        }

        libusb_free_config_descriptor(config);
        return;
    }
}

static int usbh_libusb_demo_list(uint16_t vid, uint16_t pid, struct libusb_device_descriptor *selected)
{
    libusb_device **list;
    struct libusb_device_descriptor desc = { 0 };
    ssize_t count;
    bool found = false;

    count = libusb_get_device_list(NULL, &list);
    if (count < 0) {
        return (int)count;
    }

    USB_LOG_RAW("libusb device list: %d devices\r\n", (int)count);
    for (ssize_t i = 0; i < count; i++) {
        libusb_get_device_descriptor(list[i], &desc);
        USB_LOG_RAW("  device[%d]: VID:PID %04x:%04x, USB %04x, release %04x, class %02x/%02x/%02x, %u configurations\r\n",
                    (int)i, desc.idVendor, desc.idProduct, desc.bcdUSB, desc.bcdDevice,
                    desc.bDeviceClass, desc.bDeviceSubClass, desc.bDeviceProtocol, desc.bNumConfigurations);
        USB_LOG_RAW("  string indexes: manufacturer %u, product %u, serial %u\r\n",
                    desc.iManufacturer, desc.iProduct, desc.iSerialNumber);
        usbh_libusb_demo_config(list[i], desc.bNumConfigurations);

        if (!found && desc.idVendor == vid && desc.idProduct == pid) {
            *selected = desc;
            found = true;
        }
    }
    libusb_free_device_list(list, 1);
    return found ? 0 : LIBUSB_ERROR_NO_DEVICE;
}

static void usbh_libusb_demo_string(libusb_device_handle *dev_handle, const char *name, uint8_t index)
{
    uint8_t buffer[128];
    int ret;

    if (index == 0) {
        return;
    }

    ret = libusb_get_string_descriptor_ascii(dev_handle, index, buffer, sizeof(buffer));
    if (ret < 0) {
        USB_LOG_RAW("  %s string error: %d\r\n", name, ret);
    } else {
        USB_LOG_RAW("  %s: %s\r\n", name, (char *)buffer);
    }
}

static void usbh_libusb_demo_print_data(const uint8_t *data, int length)
{
    for (int i = 0; i < length; i++) {
        USB_LOG_RAW(" %02x", data[i]);
    }
    USB_LOG_RAW("\r\n");
}

static int usbh_libusb_demo_bulk_sync(libusb_device_handle *dev_handle, uint8_t bulk_out, uint8_t bulk_in)
{
    uint8_t *out = g_libusb_demo_buffer[LIBUSB_DEMO_BULK_COUNT];
    uint8_t *in = g_libusb_demo_buffer[0];
    int transferred;
    int ret;

    memset(out, 0xaa, LIBUSB_DEMO_BULK_LEN);
    ret = libusb_bulk_transfer(dev_handle, bulk_out, out, LIBUSB_DEMO_BULK_LEN, &transferred, LIBUSB_DEMO_TIMEOUT);
    USB_LOG_RAW("libusb sync bulk OUT: ret %d, %d bytes\r\n", ret, transferred);
    if (ret < 0) {
        return ret;
    }

    ret = libusb_bulk_transfer(dev_handle, bulk_in, in, LIBUSB_DEMO_BULK_LEN, &transferred, LIBUSB_DEMO_TIMEOUT);
    USB_LOG_RAW("libusb sync bulk IN: ret %d, %d bytes", ret, transferred);
    usbh_libusb_demo_print_data(in, transferred);
    return ret;
}

static void usbh_libusb_demo_callback(struct libusb_transfer *transfer)
{
    usb_osal_sem_give(transfer->user_data);
}

static int usbh_libusb_demo_bulk_async(libusb_device_handle *dev_handle, uint8_t bulk_out, uint8_t bulk_in)
{
    struct libusb_transfer *transfers[LIBUSB_DEMO_TRANSFER_COUNT] = { 0 };
    struct libusb_transfer *transfer;
    usb_osal_sem_t waitsem;
    uint8_t *buffer;
    uint8_t endpoint;
    unsigned int submitted = 0;
    int ret = 0;

    waitsem = usb_osal_sem_create_counting();
    if (!waitsem) {
        return LIBUSB_ERROR_NO_MEM;
    }

    /* Queue IN first so reads are ready when the device echoes OUT data. */
    for (unsigned int i = 0; i < LIBUSB_DEMO_TRANSFER_COUNT; i++) {
        transfer = libusb_alloc_transfer(0);
        if (!transfer) {
            ret = LIBUSB_ERROR_NO_MEM;
            break;
        }
        transfers[i] = transfer;

        buffer = g_libusb_demo_buffer[i];
        endpoint = bulk_in;
        if (i >= LIBUSB_DEMO_BULK_COUNT) {
            endpoint = bulk_out;
            memset(buffer, 0xaa, LIBUSB_DEMO_BULK_LEN);
        }

        libusb_fill_bulk_transfer(transfer, dev_handle, endpoint, buffer, LIBUSB_DEMO_BULK_LEN,
                                  usbh_libusb_demo_callback, waitsem, 0);
        ret = libusb_submit_transfer(transfer);
        if (ret < 0) {
            break;
        }
        submitted++;
    }

    if (ret < 0) {
        for (unsigned int i = 0; i < submitted; i++) {
            libusb_cancel_transfer(transfers[i]);
        }
    }
    for (unsigned int i = 0; i < submitted; i++) {
        usb_osal_sem_take(waitsem, USB_OSAL_WAITING_FOREVER);
    }

    for (unsigned int i = 0; i < submitted; i++) {
        transfer = transfers[i];
        if (i < LIBUSB_DEMO_BULK_COUNT) {
            USB_LOG_RAW("libusb async bulk IN[%u]: status %d, %d bytes", i, transfer->status, transfer->actual_length);
            usbh_libusb_demo_print_data(transfer->buffer, transfer->actual_length);
        } else {
            USB_LOG_RAW("libusb async bulk OUT[%u]: status %d, %d bytes\r\n",
                        i - LIBUSB_DEMO_BULK_COUNT, transfer->status, transfer->actual_length);
        }
        if (ret == 0 && transfer->status != LIBUSB_TRANSFER_COMPLETED) {
            ret = LIBUSB_ERROR_IO;
        }
    }

    for (unsigned int i = 0; i < LIBUSB_DEMO_TRANSFER_COUNT; i++) {
        libusb_free_transfer(transfers[i]);
    }
    usb_osal_sem_delete(waitsem);
    return ret;
}

/* Run after enumeration with a bulk OUT and a bulk IN endpoint on the same interface. */
int usbh_libusb_demo(uint16_t vid, uint16_t pid, uint8_t bulk_intf, uint8_t bulk_out, uint8_t bulk_in)
{
    struct libusb_device_descriptor desc = { 0 };
    libusb_device_handle *dev_handle;
    int ret;

    ret = usbh_libusb_demo_list(vid, pid, &desc);
    if (ret < 0) {
        return ret;
    }

    dev_handle = libusb_open_device_with_vid_pid(NULL, vid, pid);
    if (!dev_handle) {
        return LIBUSB_ERROR_NO_DEVICE;
    }

    usbh_libusb_demo_string(dev_handle, "manufacturer", desc.iManufacturer);
    usbh_libusb_demo_string(dev_handle, "product", desc.iProduct);
    usbh_libusb_demo_string(dev_handle, "serial", desc.iSerialNumber);

    ret = libusb_claim_interface(dev_handle, bulk_intf);
    if (ret < 0) {
        USB_LOG_RAW("libusb claim interface %u failed: %d\r\n", bulk_intf, ret);
    } else {
        ret = usbh_libusb_demo_bulk_sync(dev_handle, bulk_out, bulk_in);
        if (ret == 0) {
            ret = usbh_libusb_demo_bulk_async(dev_handle, bulk_out, bulk_in);
        }
        libusb_release_interface(dev_handle, bulk_intf);
    }

    libusb_close(dev_handle);
    return ret;
}
#endif
