/*
 * Copyright (c) 2022, sakumisu
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef USBH_VIDEO_H
#define USBH_VIDEO_H

#include "usb_video.h"

#define USBH_VIDEO_FORMAT_YUY2         0
#define USBH_VIDEO_FORMAT_MJPEG        1
#define USBH_VIDEO_FORMAT_NV12         2
#define USBH_VIDEO_FORMAT_NV21         3
#define USBH_VIDEO_FORMAT_M420         4
#define USBH_VIDEO_FORMAT_I420         5
#define USBH_VIDEO_FORMAT_UYVY         6
#define USBH_VIDEO_FORMAT_H264         7
#define USBH_VIDEO_FORMAT_H265         8
#define USBH_VIDEO_FORMAT_VP8          9
#define USBH_VIDEO_FORMAT_YV12         10
#define USBH_VIDEO_FORMAT_Y8           11
#define USBH_VIDEO_FORMAT_Y16          12
#define USBH_VIDEO_FORMAT_RGB565       13
#define USBH_VIDEO_FORMAT_BGR24        14
#define USBH_VIDEO_FORMAT_BGR32        15
#define USBH_VIDEO_FORMAT_Z16          16
#define USBH_VIDEO_FORMAT_BGGR8        17
#define USBH_VIDEO_FORMAT_GBRG8        18
#define USBH_VIDEO_FORMAT_GRBG8        19
#define USBH_VIDEO_FORMAT_RGGB8        20
#define USBH_VIDEO_FORMAT_BGGR16       21
#define USBH_VIDEO_FORMAT_GBRG16       22
#define USBH_VIDEO_FORMAT_GRBG16       23
#define USBH_VIDEO_FORMAT_RGGB16       24
#define USBH_VIDEO_FORMAT_VP9          25
#define USBH_VIDEO_FORMAT_UNCOMPRESSED 0xfe /* Select the first matching uncompressed format. */
#define USBH_VIDEO_FORMAT_UNKNOWN      0xff

#ifndef CONFIG_USBHOST_VIDEO_MAX_FRAMES
#define CONFIG_USBHOST_VIDEO_MAX_FRAMES 12
#endif

#ifndef CONFIG_USBHOST_VIDEO_MAX_FORMATS
#define CONFIG_USBHOST_VIDEO_MAX_FORMATS 8
#endif

struct usbh_video_resolution {
    uint16_t wWidth;
    uint16_t wHeight;
    uint32_t dwDefaultFrameInterval;
};

struct usbh_video_format {
    struct usbh_video_resolution frame[CONFIG_USBHOST_VIDEO_MAX_FRAMES];
    uint8_t format_type;
    uint8_t format_subtype;
    uint8_t bits_per_pixel;
    bool variable_size;
    uint8_t num_of_frames;
};

struct usbh_videoframe {
    uint8_t *frame_buf;
    uint32_t frame_bufsize; /* Exact frame size for raw video, buffer capacity for compressed video. */
    uint32_t frame_format;
    uint32_t frame_size;
};

struct usbh_videostreaming {
    struct usbh_videoframe *frame;
    uint32_t frame_format;
    uint32_t bufoffset;
    uint16_t width;
    uint16_t height;

    bool frame_err_flag;
    int8_t frame_fid;
    bool frame_ended;

    struct {
        uint8_t header[12];
        unsigned int header_size;
        int skip_payload;
        uint32_t payload_size;
        uint32_t max_payload_size;
    } bulk;
};

struct usbh_video {
    struct usbh_hubport *hport;
    struct usbh_endpoint *isoin;  /* ISO IN endpoint */
    struct usbh_endpoint *bulkin; /* Bulk IN endpoint */

    uint8_t ctrl_intf; /* interface number */
    uint8_t data_intf; /* interface number */
    uint8_t minor;
    /* Keep the UVC 1.5 extension even when the device class uses UVC 1.1. */
    union {
        struct video_probe_and_commit_controls probe;
        uint8_t probe_data[48];
    };
    union {
        struct video_probe_and_commit_controls commit;
        uint8_t commit_data[48];
    };
    uint8_t control_size;
    uint16_t isoin_mps;
    bool is_opened;
    uint8_t current_format;
    bool is_bulk;
    uint16_t bcdVDC;
    uint8_t num_of_intf_altsettings;
    uint8_t num_of_formats;
    struct usbh_video_format format[CONFIG_USBHOST_VIDEO_MAX_FORMATS];

    void *user_data;
};

#ifdef __cplusplus
extern "C" {
#endif

static inline bool usbh_video_format_is_compressed(uint32_t format)
{
    return format == USBH_VIDEO_FORMAT_MJPEG || format == USBH_VIDEO_FORMAT_H264 ||
           format == USBH_VIDEO_FORMAT_H265 || format == USBH_VIDEO_FORMAT_VP8 ||
           format == USBH_VIDEO_FORMAT_VP9;
}

int usbh_video_get(struct usbh_video *video_class, uint8_t request, uint8_t intf, uint8_t entity_id, uint8_t cs, uint8_t *buf, uint16_t len);
int usbh_video_set(struct usbh_video *video_class, uint8_t request, uint8_t intf, uint8_t entity_id, uint8_t cs, uint8_t *buf, uint16_t len);

int usbh_video_open(struct usbh_video *video_class,
                    uint8_t format_type,
                    uint16_t wWidth,
                    uint16_t wHeight,
                    uint8_t altsetting);
int usbh_video_close(struct usbh_video *video_class);

void usbh_video_run(struct usbh_video *video_class);
void usbh_video_stop(struct usbh_video *video_class);

#ifdef __cplusplus
}
#endif

#endif /* USBH_VIDEO_H */
