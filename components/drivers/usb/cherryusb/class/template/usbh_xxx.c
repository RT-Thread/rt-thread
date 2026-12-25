#include "usbh_core.h"
#include "usbh_xxx.h"

#define DEV_FORMAT "/dev/xxx"

#define CONFIG_USBHOST_MAX_CUSTOM_CLASS 1
static struct usbh_xxx g_xxx_class[CONFIG_USBHOST_MAX_CUSTOM_CLASS];
static uint32_t g_devinuse = 0;

static struct usbh_xxx *usbh_xxx_class_alloc(void)
{
    uint8_t devno;
    size_t flags = usb_osal_enter_critical_section();

    for (devno = 0; devno < CONFIG_USBHOST_MAX_CUSTOM_CLASS; devno++) {
        if ((g_devinuse & (1U << devno)) == 0) {
            g_devinuse |= (1U << devno);
            usb_osal_leave_critical_section(flags);

            memset(&g_xxx_class[devno], 0, sizeof(struct usbh_xxx));
            g_xxx_class[devno].minor = devno;
            return &g_xxx_class[devno];
        }
    }
    usb_osal_leave_critical_section(flags);
    return NULL;
}

static void usbh_xxx_class_free(struct usbh_xxx *xxx_class)
{
    uint8_t devno = xxx_class->minor;
    size_t flags;

    memset(xxx_class, 0, sizeof(struct usbh_xxx));
    flags = usb_osal_enter_critical_section();
    if (devno < 32) {
        g_devinuse &= ~(1U << devno);
    }
    usb_osal_leave_critical_section(flags);
}

static int usbh_xxx_connect(struct usbh_hubport *hport, uint8_t intf)
{
    struct usbh_xxx *xxx_class = usbh_xxx_class_alloc();
    if (xxx_class == NULL) {
        USB_LOG_ERR("Fail to alloc xxx_class\r\n");
        return -USB_ERR_NOMEM;
    }

    xxx_class->hport = hport;
    xxx_class->intf = intf;
    usbh_set_intf_data(hport, intf, xxx_class);

    strncpy(hport->config.intf[intf].devname, DEV_FORMAT, CONFIG_USBHOST_DEV_NAMELEN);
    USB_LOG_INFO("Register xxx Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_xxx_run(xxx_class);
    return 0;
}


static int usbh_xxx_disconnect(struct usbh_hubport *hport, uint8_t intf)
{
    int ret = 0;

    struct usbh_xxx *xxx_class = (struct usbh_xxx *)usbh_get_intf_data(hport, intf);

    if (xxx_class->xxxin) {
        usbh_kill_urb(&xxx_class->xxxin_urb);
    }

    if (xxx_class->xxxout) {
        usbh_kill_urb(&xxx_class->xxxout_urb);
    }

    USB_LOG_INFO("Unregister xxx Class:%s\r\n", hport->config.intf[intf].devname);
    usbh_xxx_stop(xxx_class);

    usbh_set_intf_data(hport, intf, NULL);
    usbh_xxx_class_free(xxx_class);
    return ret;
}

__WEAK void usbh_xxx_run(struct usbh_xxx *xxx_class)
{
}

__WEAK void usbh_xxx_stop(struct usbh_xxx *xxx_class)
{
}

static const struct usbh_class_driver xxx_class_driver = {
    .driver_name = "xxx",
    .connect = usbh_xxx_connect,
    .disconnect = usbh_xxx_disconnect
};

CLASS_INFO_DEFINE const struct usbh_class_info xxx_class_info = {
    .match_flags = USB_CLASS_MATCH_INTF_CLASS | USB_CLASS_MATCH_INTF_SUBCLASS | USB_CLASS_MATCH_INTF_PROTOCOL,
    .bInterfaceClass = 0,
    .bInterfaceSubClass = 0,
    .bInterfaceProtocol = 0,
    .id_table = NULL,
    .class_driver = &xxx_class_driver
};
