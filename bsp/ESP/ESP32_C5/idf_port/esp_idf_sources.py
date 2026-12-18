# SPDX-License-Identifier: Apache-2.0
"""ESP-IDF 6.1 files used by the RT-Thread ESP32-C5 port, relative to components/."""

CORE_SOURCES = {
    'app_update': 'esp_ota_ops.c',
    'bootloader_support/bootloader_flash/src': """
        bootloader_flash.c bootloader_flash_config_esp32c5.c flash_qio_mode.c
    """,
    'bootloader_support/src': """
        bootloader_clock_init.c bootloader_common.c bootloader_common_loader.c
        bootloader_console.c bootloader_efuse.c bootloader_init.c bootloader_mem.c
        bootloader_random.c bootloader_random_esp32c5.c bootloader_sha.c bootloader_utility.c
        esp_image_format.c flash_encrypt.c flash_partitions.c secure_boot.c
    """,
    'bootloader_support/src/esp32c5': 'bootloader_esp32c5.c bootloader_soc.c',
    'cxx': 'cxx_exception_stubs.cpp cxx_guards.cpp',
    'efuse/esp32c5': """
        esp_efuse_fields.c esp_efuse_rtc_calib.c esp_efuse_table.c esp_efuse_utility.c
    """,
    'efuse/src': 'esp_efuse_api.c esp_efuse_fields.c esp_efuse_utility.c',
    'efuse/src/efuse_controller/keys/with_key_purposes': 'esp_efuse_api_key.c',
    'esp_app_format': 'esp_app_desc.c',
    'esp_common/src': 'esp_err_to_name.c',
    'esp_driver_dma/src': 'esp_async_memcpy.c gdma.c',
    'esp_driver_gpio/src': 'dedic_gpio.c gpio.c rtc_io.c',
    'esp_driver_gptimer/src': 'gptimer.c gptimer_common.c',
    'esp_driver_i2s': 'i2s_common.c i2s_pdm.c i2s_std.c i2s_tdm.c',
    'esp_driver_ledc/src': 'ledc.c',
    'esp_driver_rmt/src': 'rmt_common.c rmt_encoder.c rmt_rx.c rmt_tx.c',
    'esp_driver_sdm/src': 'sdm.c',
    'esp_driver_sdspi/src': 'sdspi_crc.c sdspi_host.c sdspi_transaction.c',
    'esp_driver_spi/src/gpspi': 'spi_common.c spi_master.c spi_slave.c spi_slave_hd.c',
    'esp_driver_tsens/src': 'temperature_sensor.c',
    'esp_driver_uart/src': 'uart.c',
    'esp_driver_usb_serial_jtag/src': 'usb_serial_jtag.c',
    'esp_hal_ana_conv': 'adc_hal.c adc_hal_common.c adc_oneshot_hal.c temperature_sensor_hal.c',
    'esp_hal_ana_conv/esp32c5': 'adc_periph.c temperature_sensor_periph.c',
    'esp_hal_clock/esp32c5': 'clk_tree_hal.c',
    'esp_hal_dma': 'gdma_hal_ahb_v2.c gdma_hal_top.c',
    'esp_hal_dma/esp32c5': 'gdma_periph.c',
    'esp_hal_gpio': 'gpio_hal.c rtc_io_hal.c sdm_hal.c',
    'esp_hal_gpio/esp32c5': 'dedic_gpio_periph.c rtc_io_periph.c sdm_periph.c',
    'esp_hal_gpspi': """
        spi_hal.c spi_hal_iram.c spi_slave_hal.c spi_slave_hal_iram.c spi_slave_hd_hal.c
    """,
    'esp_hal_gpspi/esp32c5': 'spi_periph.c',
    'esp_hal_i2c': 'i2c_hal.c i2c_hal_iram.c',
    'esp_hal_i2c/esp32c5': 'i2c_periph.c',
    'esp_hal_i2s': 'i2s_hal.c',
    'esp_hal_i2s/esp32c5': 'i2s_periph.c',
    'esp_hal_ledc': 'ledc_hal.c ledc_hal_iram.c',
    'esp_hal_ledc/esp32c5': 'ledc_periph.c',
    'esp_hal_mspi': """
        spi_flash_encrypt_hal_iram.c spi_flash_hal.c spi_flash_hal_gpspi.c spi_flash_hal_iram.c
    """,
    'esp_hal_mspi/esp32c5': 'mspi_periph.c',
    'esp_hal_pmu': 'brownout_hal.c',
    'esp_hal_pmu/esp32c5': 'pau_hal.c pmu_hal.c',
    'esp_hal_regi2c/esp32c5': 'regi2c_impl.c',
    'esp_hal_rmt': 'rmt_hal.c',
    'esp_hal_rmt/esp32c5': 'rmt_periph.c',
    'esp_hal_security': """
        aes_hal.c apm_hal.c ds_hal.c hmac_hal.c huk_hal.c key_mgr_hal.c mpi_hal.c sha_hal.c
    """,
    'esp_hal_systimer': 'systimer_hal.c',
    'esp_hal_timg': 'timer_hal.c',
    'esp_hal_timg/esp32c5': 'timer_periph.c',
    'esp_hal_uart': 'uart_hal.c uart_hal_iram.c',
    'esp_hal_uart/esp32c5': 'uart_periph.c',
    'esp_hal_wdt': 'wdt_hal_iram.c',
    'esp_hw_support': """
        adc_share_hw_ctrl.c clk_ctrl_os.c clk_utils.c cpu.c esp_clk.c esp_gpio_reserve.c
        esp_memory_utils.c heap_align_hw.c hw_random.c intr_alloc.c mac_addr.c periph_ctrl.c
        pmu_share_hw.c regi2c_ctrl.c rtc_module.c sar_periph_ctrl_common.c sar_tsens_ctrl.c
        sleep_cache.c sleep_console.c sleep_event.c sleep_gpio.c sleep_modem.c sleep_modes.c
        sleep_mspi.c sleep_retention.c sleep_system_peripheral.c sleep_uart.c sleep_usb.c
        spi_bus_lock.c spi_share_hw_ctrl.c
    """,
    'esp_hw_support/lowpower/port/esp32c5': 'sleep_clock.c sleep_modem_state.c',
    'esp_hw_support/modem': 'modem_clock.c',
    'esp_hw_support/modem/port/esp32c5': 'modem_clock_impl.c',
    'esp_hw_support/mspi/mspi_intr': 'mspi_intr.c',
    'esp_hw_support/mspi/mspi_timing_tuning': 'mspi_timing_tuning.c',
    'esp_hw_support/mspi/mspi_timing_tuning/port/esp32c5': 'mspi_timing_config.c',
    'esp_hw_support/mspi/mspi_timing_tuning/tuning_scheme_impl': 'mspi_timing_by_mspi_delay.c',
    'esp_hw_support/port': 'esp_clk_tree_common.c pau_regdma.c regdma_link.c',
    'esp_hw_support/port/esp32c5': """
        chip_info.c cpu_region_protect.c esp_clk_tree.c esp_cpu_intr.c io_mux.c ocode_init.c
        peripheral_domain_pd.c pmu_init.c pmu_param.c pmu_pvt.c pmu_sleep.c rtc_clk.c
        rtc_clk_init.c rtc_time.c sar_periph_ctrl.c system_periph_retention.c systimer.c
    """,
    'esp_hw_support/power_supply': 'brownout.c',
    'esp_libc/src': """
        abort.c assert.c heap.c locks.c newlib_init.c poll.c realpath.c reent_init.c
        reent_syscalls.c stdatomic.c syscalls.c sysconf.c termios.c time.c timekeeping.c
    """,
    'esp_libc/src/port': 'esp_time_impl.c',
    'esp_mm': 'esp_cache_msync.c esp_cache_utils.c esp_mmu_map.c',
    'esp_mm/port/esp32c5': 'ext_mem_layout.c',
    'esp_partition': 'partition.c partition_target.c',
    'esp_pm': 'pm_c5_flash_freq_limit.c pm_impl.c pm_locks.c pm_trace.c',
    'esp_ringbuf': 'ringbuf.c',
    'esp_rom/patches': """
        esp_rom_cache_esp32c5.c esp_rom_cache_writeback_esp32c5_esp32c61_esp32h4.c esp_rom_crc.c
        esp_rom_efuse.c esp_rom_spiflash.c esp_rom_sys.c
    """,
    'esp_security/src': """
        esp_crypto_lock.c esp_crypto_periph_clk.c esp_ds.c esp_hmac.c esp_key_mgr.c
    """,
    'esp_security/src/esp32c5': 'esp_crypto_clk.c',
    'esp_system': """
        crosscore_int.c eh_frame_parser.c esp_err.c esp_ipc.c esp_system.c freertos_hooks.c
        int_wdt.c panic.c stack_check.c startup.c startup_funcs.c system_time.c ubsan.c xt_wdt.c
    """,
    'esp_system/port': 'cpu_start.c esp_system_chip.c panic_handler.c',
    'esp_system/port/arch/riscv': """
        debug_helpers.c debug_stubs.c expression_with_stack.c panic_arch.c
    """,
    'esp_system/port/soc/esp32c5': 'cache_err_int.c clk.c reset_reason.c system_internal.c',
    'esp_system/task_wdt': 'task_wdt.c task_wdt_impl_timergroup.c',
    'esp_timer/src': """
        esp_timer.c esp_timer_impl_common.c esp_timer_impl_systimer.c esp_timer_init.c
        ets_timer_legacy.c system_time.c
    """,
    'hal': 'cache_hal.c efuse_hal.c mmu_hal.c',
    'hal/esp32c5': 'efuse_hal.c modem_clock_hal.c',
    'heap': 'heap_caps.c heap_caps_base.c heap_caps_init.c multi_heap.c',
    'heap/port': 'memory_layout_utils.c',
    'heap/port/esp32c5': 'memory_layout.c',
    'heap/rom_patches': 'rom_patch_multi_heap.c rom_patch_tlsf.c',
    'log/src': 'log.c log_format_text.c log_print.c log_timestamp_common.c util.c',
    'log/src/buffer': 'log_buffers.c',
    'log/src/log_level': 'log_level.c',
    'log/src/log_level/tag_log_level': 'tag_log_level.c',
    'log/src/log_level/tag_log_level/linked_list': 'log_linked_list.c',
    'log/src/os': 'log_lock.c log_timestamp.c log_write.c util.c',
    'mbedtls/esp_crt_bundle': 'esp_crt_bundle.c',
    'mbedtls/mbedtls/library': """
        debug.c error.c mbedtls_config.c mps_reader.c mps_trace.c pkcs7.c ssl_cache.c
        ssl_ciphersuites.c ssl_client.c ssl_cookie.c ssl_debug_helpers_generated.c ssl_msg.c
        ssl_ticket.c ssl_tls.c ssl_tls12_client.c ssl_tls12_server.c ssl_tls13_client.c
        ssl_tls13_generic.c ssl_tls13_keys.c ssl_tls13_server.c timing.c version.c
        version_features.c x509.c x509_create.c x509_crl.c x509_crt.c x509_csr.c x509_oid.c
        x509write.c x509write_crt.c x509write_csr.c
    """,
    'mbedtls/mbedtls/tf-psa-crypto/core': '*.c',
    'mbedtls/mbedtls/tf-psa-crypto/drivers/builtin/src': '*.c',
    'mbedtls/mbedtls/tf-psa-crypto/extras': '*.c',
    'mbedtls/mbedtls/tf-psa-crypto/platform': '*.c',
    'mbedtls/mbedtls/tf-psa-crypto/utilities': '*.c',
    'mbedtls/port': """
        esp_hardware.c esp_hmac_pbkdf2.c esp_mem.c esp_platform_time.c esp_psa_crypto_init.c
        esp_timing.c mbedtls_debug.c
    """,
    'mbedtls/port/aes': '*.c',
    'mbedtls/port/aes/dma': 'esp_aes_dma_core.c esp_aes_gdma_impl.c',
    'mbedtls/port/bignum': '*.c',
    'mbedtls/port/crypto_shared_gdma': 'esp_crypto_shared_gdma.c',
    'mbedtls/port/psa_crypto_storage': 'esp_psa_key_file.c',
    'mbedtls/port/psa_driver/esp_aes': 'psa_crypto_driver_esp_aes_gcm.c',
    'mbedtls/port/psa_driver/esp_mac': 'psa_crypto_driver_esp_hmac_opaque.c',
    'mbedtls/port/psa_driver/esp_md': 'psa_crypto_driver_esp_md5.c',
    'mbedtls/port/psa_driver/esp_sha': 'psa_crypto_driver_esp_sha.c',
    'mbedtls/port/psa_driver/esp_sha/core': '*.c',
    'mbedtls/port/sha': 'esp_sha.c',
    'mbedtls/port/sha/core': 'esp_sha_gdma_impl.c sha.c',
    'pthread': 'pthread.c pthread_cond_var.c pthread_local_storage.c pthread_rwlock.c',
    'riscv': """
        instruction_decode.c interrupt.c interrupt_clic.c rv_utils.c vectors.S vectors_clic.S
        vectors_rtthread.S
    """,
    'rtthread/scons': 'event_list.c idf_additions_wrapper.c port_compat.c',
    'soc': 'dport_access_common.c lldesc.c',
    'soc/esp32c5': 'gpio_periph.c interrupts.c mpi_periph.c',
    'spi_flash': """
        cache_utils.c esp_flash_api.c esp_flash_spi_init.c flash_brownout_hook.c flash_mmap.c
        flash_ops.c memspi_host_driver.c spi_flash_chip_boya.c spi_flash_chip_drivers.c
        spi_flash_chip_gd.c spi_flash_chip_generic.c spi_flash_chip_issi.c spi_flash_chip_mxic.c
        spi_flash_chip_mxic_opi.c spi_flash_chip_th.c spi_flash_chip_winbond.c
        spi_flash_os_func_app.c spi_flash_os_func_noos.c
    """,
}

ADC_SOURCES = {
    'esp_adc': 'adc_cali.c adc_cali_curve_fitting.c adc_common.c adc_continuous.c adc_oneshot.c',
    'esp_adc/esp32c5': 'curve_fitting_coefficients.c',
}

I2C_LEGACY_SOURCES = {
    'driver/i2c': 'i2c.c',
}

I2C_MASTER_SOURCES = {
    'esp_driver_i2c': 'i2c_common.c i2c_master.c',
}

RADIO_SOURCES = {
    'esp_coex/esp32c5': 'esp_coex_adapter.c',
    'esp_coex/src': 'coexist.c',
    'esp_event': 'default_event_loop.c esp_event.c esp_event_private.c',
    'esp_phy/esp32c5': 'phy_init_data.c',
    'esp_phy/src': 'btbb_init.c lib_printf.c phy_common.c phy_init.c phy_override.c',
    'esp_wifi/esp32c5': 'esp_adapter.c',
    'esp_wifi/regulatory': 'esp_wifi_regulatory.c',
    'esp_wifi/src': """
        lib_printf.c mesh_event.c smartconfig.c wifi_default_ap.c wifi_init.c wifi_netif.c
    """,
    'nvs_flash/src': """
        nvs_api.cpp nvs_bootloader_aes.c nvs_bootloader_xts_aes.c nvs_cxx_api.cpp
        nvs_encrypted_partition.cpp nvs_handle_locked.cpp nvs_handle_simple.cpp
        nvs_item_hash_list.cpp nvs_page.cpp nvs_pagemanager.cpp nvs_partition.cpp
        nvs_partition_lookup.cpp nvs_partition_manager.cpp nvs_platform.cpp nvs_storage.cpp
        nvs_types.cpp
    """,
    'wpa_supplicant/esp_supplicant/src': """
        esp_common.c esp_hostap.c esp_owe.c esp_wpa3.c esp_wpa_main.c esp_wpas_glue.c esp_wps.c
    """,
    'wpa_supplicant/esp_supplicant/src/crypto': """
        crypto_mbedtls-bignum.c crypto_mbedtls-ec.c crypto_mbedtls-rsa.c crypto_mbedtls.c
        tls_mbedtls.c
    """,
    'wpa_supplicant/port': 'eloop.c os_xtensa.c',
    'wpa_supplicant/src/ap': """
        ap_config.c ieee802_11.c ieee802_1x.c pmksa_cache_auth.c sta_info.c wpa_auth.c
        wpa_auth_ie.c
    """,
    'wpa_supplicant/src/common': 'dragonfly.c ieee802_11_common.c sae.c wpa_common.c',
    'wpa_supplicant/src/crypto': """
        aes-ccm.c aes-gcm.c aes-omac1.c aes-siv.c aes-unwrap.c aes-wrap.c ccmp.c crypto_ops.c
        des-internal.c dh_group5.c dh_groups.c md4-internal.c ms_funcs.c rc4.c sha1-prf.c
        sha1-tlsprf.c sha1-tprf.c sha256-kdf.c sha256-prf.c sha256-tlsprf.c sha384-prf.c
        sha384-tlsprf.c
    """,
    'wpa_supplicant/src/eap_common': 'eap_wsc_common.c',
    'wpa_supplicant/src/eap_peer': """
        chap.c eap.c eap_common.c eap_fast.c eap_fast_common.c eap_mschapv2.c eap_peap.c
        eap_peap_common.c eap_tls.c eap_tls_common.c eap_ttls.c mschapv2.c
    """,
    'wpa_supplicant/src/rsn_supp': 'pmksa_cache.c wpa.c wpa_ie.c',
    'wpa_supplicant/src/utils': """
        base64.c bitfield.c common.c ext_password.c json.c uuid.c wpa_debug.c wpabuf.c
    """,
    'wpa_supplicant/src/wps': """
        wps.c wps_attr_build.c wps_attr_parse.c wps_attr_process.c wps_common.c wps_dev_attr.c
        wps_enrollee.c
    """,
}

BLE_SOURCES = {
    'bt/common/api': 'esp_blufi_api.c',
    'bt/common/btc/core': 'btc_alarm.c btc_manage.c btc_task.c',
    'bt/common/btc/profile/esp/blufi': 'blufi_prf.c blufi_protocol.c',
    'bt/common/btc/profile/esp/blufi/nimble_host': 'esp_blufi.c',
    'bt/common/osi': """
        alarm.c allocator.c buffer.c config.c fixed_pkt_queue.c fixed_queue.c future.c
        hash_functions.c hash_map.c list.c mutex.c osi.c pkt_queue.c semaphore.c thread.c
    """,
    'bt/controller/esp32c5': 'ble.c bt.c',
    'bt/host/nimble/nimble/nimble/host/services/ans/src': 'ble_svc_ans.c',
    'bt/host/nimble/nimble/nimble/host/services/bas/src': 'ble_svc_bas.c',
    'bt/host/nimble/nimble/nimble/host/services/dis/src': 'ble_svc_dis.c',
    'bt/host/nimble/nimble/nimble/host/services/gap/src': 'ble_svc_gap.c',
    'bt/host/nimble/nimble/nimble/host/services/gatt/src': 'ble_svc_gatt.c',
    'bt/host/nimble/nimble/nimble/host/services/ias/src': 'ble_svc_ias.c',
    'bt/host/nimble/nimble/nimble/host/services/ipss/src': 'ble_svc_ipss.c',
    'bt/host/nimble/nimble/nimble/host/services/lls/src': 'ble_svc_lls.c',
    'bt/host/nimble/nimble/nimble/host/services/tps/src': 'ble_svc_tps.c',
    'bt/host/nimble/nimble/nimble/host/src': """
        ble_att.c ble_att_clt.c ble_att_cmd.c ble_att_svr.c ble_eddystone.c ble_gap.c
        ble_gattc.c ble_gatts.c ble_gatts_lcl.c ble_hs.c ble_hs_adv.c ble_hs_atomic.c
        ble_hs_cfg.c ble_hs_conn.c ble_hs_flow.c ble_hs_hci.c ble_hs_hci_cmd.c ble_hs_hci_evt.c
        ble_hs_hci_util.c ble_hs_id.c ble_hs_log.c ble_hs_mbuf.c ble_hs_misc.c ble_hs_mqueue.c
        ble_hs_periodic_sync.c ble_hs_pvcy.c ble_hs_resolv.c ble_hs_shutdown.c ble_hs_startup.c
        ble_hs_stop.c ble_ibeacon.c ble_l2cap.c ble_l2cap_coc.c ble_l2cap_sig.c
        ble_l2cap_sig_cmd.c ble_sm.c ble_sm_alg.c ble_sm_cmd.c ble_sm_lgcy.c ble_sm_sc.c
        ble_store.c ble_store_util.c ble_uuid.c
    """,
    'bt/host/nimble/nimble/nimble/host/store/config/src': 'ble_store_config.c ble_store_nvs.c',
    'bt/host/nimble/nimble/nimble/host/store/ram/src': 'ble_store_ram.c',
    'bt/host/nimble/nimble/nimble/host/util/src': 'addr.c',
    'bt/host/nimble/nimble/nimble/transport/esp_ipc/src': 'hci_esp_ipc.c',
    'bt/host/nimble/nimble/nimble/transport/src': 'transport.c',
    'bt/host/nimble/nimble/porting/nimble/src': 'nimble_port.c',
    'bt/host/nimble/nimble/porting/npl/freertos/src': 'nimble_port_freertos.c',
    'bt/host/nimble/port/src': 'esp_nimble_mem.c nvs_port.c',
    'bt/porting/mem': 'bt_osi_mem.c os_mempool.c os_msys_init.c',
    'bt/porting/npl/freertos/src': 'npl_os_freertos.c',
    'bt/porting/transport/driver/vhci': 'hci_driver_nimble.c',
    'bt/porting/transport/src': 'hci_transport.c',
    'esp_netif': 'esp_netif_defaults.c esp_netif_handlers.c esp_netif_objects.c',
    'esp_netif/loopback': 'esp_netif_loopback.c',
    'esp_netif/lwip': 'esp_netif_lwip.c esp_netif_lwip_defaults.c',
    'esp_netif/lwip/netif': 'esp_pbuf_ref.c ethernetif.c wlanif.c',
    'lwip/apps/dhcpserver': 'dhcpserver.c',
    'lwip/apps/ping': 'ping_sock.c',
    'lwip/apps/sntp': 'sntp.c',
    'lwip/lwip/src/api': """
        api_lib.c api_msg.c err.c if_api.c netbuf.c netdb.c netifapi.c sockets.c tcpip.c
    """,
    'lwip/lwip/src/apps/netbiosns': 'netbiosns.c',
    'lwip/lwip/src/apps/sntp': 'sntp.c',
    'lwip/lwip/src/core': """
        def.c dns.c inet_chksum.c init.c ip.c mem.c memp.c netif.c pbuf.c raw.c stats.c sys.c
        tcp.c tcp_in.c tcp_out.c timeouts.c udp.c
    """,
    'lwip/lwip/src/core/ipv4': """
        autoip.c dhcp.c etharp.c icmp.c igmp.c ip4.c ip4_addr.c ip4_frag.c ip4_napt.c
    """,
    'lwip/lwip/src/core/ipv6': """
        dhcp6.c ethip6.c icmp6.c inet6.c ip6.c ip6_addr.c ip6_frag.c mld6.c nd6.c
    """,
    'lwip/lwip/src/netif': 'bridgeif.c bridgeif_fdb.c ethernet.c slipif.c',
    'lwip/lwip/src/netif/ppp': """
        auth.c ccp.c chap-md5.c chap-new.c chap_ms.c demand.c eap.c ecp.c eui64.c fsm.c ipcp.c
        ipv6cp.c lcp.c magic.c mppe.c multilink.c ppp.c pppapi.c pppcrypt.c pppoe.c pppol2tp.c
        pppos.c upap.c utils.c vj.c
    """,
    'lwip/port': 'sockets_ext.c',
    'lwip/port/debug': 'lwip_debug.c',
    'lwip/port/freertos': 'sys_arch.c',
    'lwip/port/hooks': 'lwip_default_hooks.c tcp_isn_default.c',
    'vfs': 'vfs.c vfs_eventfd.c vfs_semihost.c',
}

CORE_INCLUDES = """
    esp_hw_support/include esp_hw_support/etm/include esp_hw_support/include/soc
    esp_hw_support/ldo/include esp_hw_support/debug_probe/include
    esp_hw_support/mspi/mspi_timing_tuning/include
    esp_hw_support/mspi/mspi_timing_tuning/tuning_scheme_impl/include
    esp_hw_support/mspi/mspi_intr/include esp_hw_support/power_supply/include
    esp_hw_support/modem/include esp_hw_support/port/include esp_hw_support/include/esp_private
    esp_hw_support/port/esp32c5/include esp_hw_support/port/esp32c5/private_include
    esp_system/include esp_system/port/include/private esp_system/port/include
    heap/include heap/tlsf heap/rom_patches/include heap/rom_patches/esp32c5 heap/private_include
    heap/tlsf/include
    esp_hal_dma/include esp_hal_dma/esp32c5/include
    esp_hal_security/esp32c5/include esp_hal_security/include
    esp_security/include esp_security/src/esp32c5 esp_security/src
    esp_hal_mspi/include esp_hal_mspi/esp32c5/include
    hal/platform_port/include hal/esp32c5/include hal/include
    esp_hal_pmu/include esp_hal_pmu/esp32c5/include
    esp_hal_gpio/include esp_hal_gpio/esp32c5/include
    esp_hal_regi2c/include esp_hal_regi2c/esp32c5/include
    esp_rom/include esp_rom/esp32c5/include esp_rom/esp32c5/include/esp32c5 esp_rom/esp32c5
    esp_pm/include
    riscv/include
    esp_app_format/include
    esp_ringbuf/include
    app_update/include
    esp_common/include esp_common/src
    bootloader_support/include bootloader_support/private_include
    bootloader_support/bootloader_flash/include bootloader_support/src
    mbedtls/port/mbedtls_rom mbedtls/port/include mbedtls/mbedtls/include mbedtls/mbedtls/library
    mbedtls/mbedtls/tf-psa-crypto/core mbedtls/mbedtls/tf-psa-crypto/drivers/builtin/src
    mbedtls/mbedtls/tf-psa-crypto/extras mbedtls/esp_crt_bundle/include
    esp_libc/platform_include esp_libc/priv_include esp_libc/src
    esp_hal_wdt/include esp_hal_wdt/esp32c5/include
    esp_hal_gpspi/include esp_hal_gpspi/esp32c5/include
    esp_hal_timg/include esp_hal_timg/esp32c5/include
    esp_hal_ledc/include esp_hal_ledc/esp32c5/include
    esp_hal_i2c/esp32c5/include esp_hal_i2c/include
    esp_hal_uart/include esp_hal_uart/esp32c5/include
    esp_hal_systimer/include esp_hal_systimer/esp32c5/include
    esp_hal_ana_conv/include esp_hal_ana_conv/esp32c5/include
    esp_hal_rmt/include esp_hal_rmt/esp32c5/include
    esp_hal_clock/include esp_hal_clock/esp32c5/include
    esp_hal_i2s/include esp_hal_i2s/esp32c5/include
    soc/include soc/esp32c5 soc/esp32c5/include soc/esp32c5/register
    esp_driver_dma/include esp_driver_dma/src
    esp_mm/include
    spi_flash/include
    esp_partition/include
    log/include log/include/esp_private log/src
    esp_driver_gpio/include esp_driver_gpio/src
    esp_driver_gptimer/include esp_driver_gptimer/src
    esp_driver_sdspi/include esp_driver_sdspi/src
    esp_driver_spi/include esp_driver_spi/src
    esp_driver_ledc/include esp_driver_ledc/src
    esp_driver_uart/include esp_driver_uart/src
    esp_driver_sdm/include esp_driver_sdm/src
    esp_driver_rmt/include esp_driver_rmt/src
    esp_driver_i2s/include
    esp_driver_tsens/include esp_driver_tsens/src
    esp_driver_usb_serial_jtag/include esp_driver_usb_serial_jtag/src
    pthread/include
    efuse/include efuse/esp32c5/include efuse/private_include efuse/esp32c5/private_include
    efuse/src
    esp_timer/include esp_timer/private_include esp_timer/src
    esp_hal_usb/include esp_hal_usb/esp32c5/include
    esp_hal_rtc_timer/include esp_hal_rtc_timer/esp32c5/include
    esp_hal_cam/include
    esp_bootloader_format/include
    esp_blockdev/include
    sdmmc/include
    esp_psram/include esp_psram/device/include esp_psram/xip_impl/include
    esp_driver_bitscrambler/include esp_driver_bitscrambler/src
    freertos/esp_additions/include
    esp_hal_sd/include esp_hal_sd/esp32c5/include
    freertos/FreeRTOS-Kernel/include
    esp_hw_support/mspi/mspi_timing_tuning/port/esp32c5
    esp_system/port/include/riscv esp_system/port/arch/riscv
    mbedtls/port/psa_driver/include mbedtls/port/psa_crypto_storage/include
    mbedtls/mbedtls/tf-psa-crypto/include mbedtls/mbedtls/tf-psa-crypto/dispatch
    mbedtls/mbedtls/tf-psa-crypto/drivers/builtin/include mbedtls/mbedtls/tf-psa-crypto/platform
    mbedtls/mbedtls/tf-psa-crypto/utilities mbedtls/port/aes/include mbedtls/port/aes/dma/include
    mbedtls/port/include/aes mbedtls/port/include/psa mbedtls/port/include/sha
    mbedtls/port/sha/core/include mbedtls/port/psa_driver/esp_rsa_ds/include
    mbedtls/port/psa_driver/esp_sha/include
""".split()

ADC_INCLUDES = """
    esp_adc/include esp_adc/interface esp_adc/esp32c5/include esp_adc/include/esp_adc
    esp_adc/include/esp_private
""".split()

I2C_LEGACY_INCLUDES = """
    driver/i2c/include driver/touch_sensor/include driver/twai/include
    esp_hal_twai/include esp_hal_twai/esp32c5/include
    esp_hal_touch_sens/include
""".split()

I2C_MASTER_INCLUDES = """
    esp_driver_i2c/include
""".split()

FREERTOS_CONFIG_INCLUDES = """
    freertos/config/include freertos/config/include/freertos freertos freertos/esp_additions
""".split()

RADIO_INCLUDES = """
    esp_coex/include esp_coex/src
    esp_wifi/include esp_wifi/wifi_apps/nan_app/include esp_wifi/include/local
    esp_wifi/wifi_apps/include
    wpa_supplicant/src wpa_supplicant/esp_supplicant/src
    esp_wifi/wifi_apps/roaming_app/include esp_wifi/wifi_apps/roaming_app/src esp_wifi/src
    wpa_supplicant/esp_supplicant/include wpa_supplicant/include wpa_supplicant/port/include
    wpa_supplicant/src/utils wpa_supplicant/src/common wpa_supplicant/src/crypto
    esp_wifi/wifi_apps/include/apps_private
    wpa_supplicant/esp_supplicant/include/esp_private
    nvs_flash/include nvs_flash/private_include nvs_flash/src
    esp_phy/include esp_phy/esp32c5/include esp_phy/src
    esp_event/include esp_event/private_include
    esp_netif/include esp_netif/private_include esp_netif/lwip
    nvs_sec_provider/include
""".split()

BLE_INCLUDES = """
    bt/include
    lwip/include lwip/include/apps lwip/lwip/src/include lwip/port/include
    lwip/port/freertos/include
    vfs/include vfs/private_include
    esp_usb_cdc_rom_console/include
    bt/include/esp32c5/include bt/common/osi/include bt/common/hci_log/include
    bt/common/api/include/api bt/common/btc/include bt/common/btc/profile/esp/blufi/include
    bt/common/btc/profile/esp/include bt/common/include bt/porting/include bt/porting/mem
    bt/porting/transport/include bt/porting/npl/freertos/include
    bt/host/nimble/nimble/porting/npl/freertos/include bt/host/nimble/port/include
    bt/host/nimble/nimble/nimble/host/include
    bt/host/nimble/nimble/nimble/host/services/ans/include
    bt/host/nimble/nimble/nimble/host/services/bas/include
    bt/host/nimble/nimble/nimble/host/services/dis/include
    bt/host/nimble/nimble/nimble/host/services/gap/include
    bt/host/nimble/nimble/nimble/host/services/gatt/include
    bt/host/nimble/nimble/nimble/host/services/ias/include
    bt/host/nimble/nimble/nimble/host/services/ipss/include
    bt/host/nimble/nimble/nimble/host/services/lls/include
    bt/host/nimble/nimble/nimble/host/services/tps/include
    bt/host/nimble/nimble/nimble/host/util/include
    bt/host/nimble/nimble/nimble/host/store/ram/include
    bt/host/nimble/nimble/nimble/host/store/config/include bt/host/nimble/nimble/nimble/include
    bt/host/nimble/nimble/nimble/include/nimble bt/host/nimble/nimble/nimble/transport/include
    bt/host/nimble/nimble/porting/nimble/include bt/host/nimble/nimble/porting/nimble/include/mem
    bt/host/nimble/esp-hci/include
    lwip/port/esp32xx/include lwip/port/esp32xx/include/arch
""".split()
