/*
 * Copyright (C) Huawei Technologies Co., Ltd. 2012-2015. All rights reserved.
 * foss@huawei.com
 *
 * If distributed as part of the Linux kernel, the following license terms
 * apply:
 *
 * * This program is free software; you can redistribute it and/or modify
 * * it under the terms of the GNU General Public License version 2 and
 * * only version 2 as published by the Free Software Foundation.
 * *
 * * This program is distributed in the hope that it will be useful,
 * * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * * GNU General Public License for more details.
 * *
 * * You should have received a copy of the GNU General Public License
 * * along with this program; if not, write to the Free Software
 * * Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA 02111-1307, USA
 *
 * Otherwise, the following license terms apply:
 *
 * * Redistribution and use in source and binary forms, with or without
 * * modification, are permitted provided that the following conditions
 * * are met:
 * * 1) Redistributions of source code must retain the above copyright
 * *    notice, this list of conditions and the following disclaimer.
 * * 2) Redistributions in binary form must reproduce the above copyright
 * *    notice, this list of conditions and the following disclaimer in the
 * *    documentation and/or other materials provided with the distribution.
 * * 3) Neither the name of Huawei nor the names of its contributors may
 * *    be used to endorse or promote products derived from this software
 * *    without specific prior written permission.
 *
 * * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 */

#include <product_config.h>
#include <linux/io.h>
#include <securec.h>
#include <osl_sem.h>
#include <osl_malloc.h>
#include <mdrv_om_common.h>
#include <uapi/linux/module.h>
#include <drv_comm.h>
#include <bsp_dump.h>
#include <bsp_om_enum.h>
#include <bsp_slice.h>
#include <bsp_pcie.h>
#include "dump_mdmext_boot_log.h"
#include "dump_mdmext_pstore_dump.h"
#include "dump_mdmext_debug.h"
#include "dump_mdmext_comm.h"
#include "dump_mdmext_core.h"
#include "dump_mdmext_area.h"
#undef THIS_MODU
#define THIS_MODU mod_dump

struct dump_mdmext_pstore_dump_s g_dump_mdmext_pstore_dump_ctrl;
#define DUMP_EXT_TEMP_BUFFER (128)
#define FASTBOOT_HEAD_SIZE (32)
void dump_mdmext_show_log(const char *data, const u32 data_len)
{
    char *temp_string = NULL;
    u32 read_p = 0, write_p = 0, write_site = 0;
    bsp_err("enter show dmesg\n");
    if (NULL == data || 0 == data_len) {
        bsp_err("args is null\n");
        return;
    }
    temp_string = (void *)kmalloc(DUMP_EXT_TEMP_BUFFER, GFP_KERNEL);
    if (NULL == temp_string) {
        bsp_err("alloc err\n");
        return;
    }
    if (memset_s(temp_string, DUMP_EXT_TEMP_BUFFER, 0, DUMP_EXT_TEMP_BUFFER)) {
        if (NULL != temp_string) {
            kfree(temp_string);
            temp_string = NULL;
        }
        bsp_err("set err\n");
        return;
    }
    read_p = 0;
    for (read_p = 0; read_p < data_len; read_p++) {
        if (0 == data[read_p] || 0xa == data[read_p] || (read_p - write_p) == (DUMP_EXT_TEMP_BUFFER - 1)) {
            if (memcpy_s(temp_string, DUMP_EXT_TEMP_BUFFER, (void *)(uintptr_t)((uintptr_t)data + write_site),
                         read_p - write_p)) {
                bsp_err("break,read_p=%d\n", read_p);
                if (NULL != temp_string) {
                    kfree(temp_string);
                    temp_string = NULL;
                }
                return;
            }
            temp_string[read_p - write_p] = '\0';
            bsp_err("%s", temp_string);
            write_p = read_p;
            write_site = read_p + 1;
            if (0 == data[read_p]) {
                bsp_err("end,read_p=%d\n", read_p);
                break;
            }
        }
    }
    if (write_p < read_p) {
        if (memcpy_s(temp_string, DUMP_EXT_TEMP_BUFFER, (void *)(uintptr_t)((uintptr_t)data + write_site),
                     read_p - write_site)) {
            bsp_err("break,read_p=%d\n", read_p);
            if (NULL != temp_string) {
                kfree(temp_string);
                temp_string = NULL;
            }
            return;
        }
        temp_string[read_p - write_site] = '\0';
        bsp_err("%s\n", temp_string);
    }
    if (NULL != temp_string) {
        kfree(temp_string);
        temp_string = NULL;
    }
    bsp_err("end show\n");
}
void bsp_show_mdmext_pstore(void)
{
    bsp_err("fulldump closed, no log\n");
}

void dump_mdmext_save_kernel_log(char* path)
{
    struct dump_mdmext_area_mntn_addr_info_s area_info = {NULL,NULL,0};
    char *addr = NULL;
    char file_name[128] = {0};

    dump_mdmext_get_backup_mntn_addr_info(&area_info);

    if (NULL == area_info.vaddr || (!area_info.len))
        return;

    addr = (char *)((char *)area_info.vaddr + DUMP_MDMEXT_LOG_BUF_OFFSET);
    dump_error("enter save kernel_log\n");
    if(0 > snprintf_s(file_name, sizeof(file_name),sizeof(file_name) - 1, "%s%s", path, "modem_kernel_print.txt")){
        dump_error("format err\n");
        return;
    }

    (void)dump_mdmext_save_file(file_name, (void *)((uintptr_t)addr), DUMP_MDMEXT_LOG_BUF_SIZE,
                          DUMP_MDMEXT_LOG_BUF_SIZE, false);

}

void dump_mdmext_kernel_log_dump(void)
{
    struct dump_mdmext_area_mntn_addr_info_s area_info = {NULL,NULL,0};
    char *addr = NULL;

    dump_mdmext_get_backup_mntn_addr_info(&area_info);

    if (NULL == area_info.vaddr || (!area_info.len))
        return;

    addr = (char *)((char *)area_info.vaddr + DUMP_MDMEXT_LOG_BUF_OFFSET);

    /* 保存log到维测空间 */
    (void)bsp_store_log_buf(addr, DUMP_MDMEXT_LOG_BUF_SIZE);

    dump_mdmext_debug_record(DUMP_MDMEXT_DEBUG_BACKUP_ERNEL_LOG, bsp_get_slice_value());

    bsp_err("kernel log dump finished!\n");

    return;
}
void dump_mdmext_pstore_dump(void)
{
    bsp_err("fulldump closed, no early_log\n");
    dump_mdmext_debug_record(DUMP_MDMEXT_DEBUG_SAVE_PSTORE, bsp_get_slice_value());

    return;
}
static int dump_mdmext_dev_pstore_callback(u32 usr_id, u32 cb_id, void *callback_args)
{
    switch (cb_id) {
        case PCIE_BOOT_INIT_DONE:
            dump_mdmext_save_boot_log();
            g_dump_mdmext_pstore_dump_ctrl.pstorePhyAddr = (uintptr_t)bsp_pcie_boot_get_bar_addr(PCIE_BAR_BOOT_LOAD);
            g_dump_mdmext_pstore_dump_ctrl.pstoreSize = (u32)bsp_pcie_boot_get_bar_size(PCIE_BAR_BOOT_LOAD);
            bsp_err("pstoreSize=0x%x\n", g_dump_mdmext_pstore_dump_ctrl.pstoreSize);
            if (0 == g_dump_mdmext_pstore_dump_ctrl.pstorePhyAddr || 0 == g_dump_mdmext_pstore_dump_ctrl.pstoreSize) {
                dump_error("PCIE_BOOT_INIT_DONE ERR\n");
                return BSP_ERROR;
            }
            g_dump_mdmext_pstore_dump_ctrl.pstoreInfo = ioremap(g_dump_mdmext_pstore_dump_ctrl.pstorePhyAddr,
                                                                g_dump_mdmext_pstore_dump_ctrl.pstoreSize);
            atomic_set(&g_dump_mdmext_pstore_dump_ctrl.pcieState, true);
            dump_error("PCIE_RC_CB_ENUM_DONE OK\n");
            break;
        case PCIE_BOOT_EXIT:
            dump_mdmext_save_boot_log();
            if (NULL != g_dump_mdmext_pstore_dump_ctrl.pstoreInfo) {
                iounmap(g_dump_mdmext_pstore_dump_ctrl.pstoreInfo);
                g_dump_mdmext_pstore_dump_ctrl.pstoreInfo = NULL;
            }
            atomic_set(&g_dump_mdmext_pstore_dump_ctrl.pcieState, false);
            dump_error("PCIE_BOOT_EXIT OK\n");
            break;
        default:
            break;
    }
    return BSP_OK;
}

int dump_mdmext_pstore_dump_init(void)
{
    /* 注册dump回调 */
    (void)bsp_dump_register_hook("mdmlog", (dump_hook)dump_mdmext_kernel_log_dump);

    g_dump_mdmext_pstore_dump_ctrl.initState = true;
    dump_error("ok!\n");

    return BSP_OK;
}
