#include "jar_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define ZIP_EOCD_SIG 0x06054b50u
#define ZIP_CD_SIG 0x02014b50u
#define ZIP_EOCD_MIN_SIZE 22u
#define ZIP_MAX_COMMENT 65535u
#define MAX_CLASS_SIZE (32u * 1024u * 1024u)

#pragma pack(push, 1)
typedef struct {
    uint32_t sig;
    uint16_t disk_num;
    uint16_t disk_start;
    uint16_t num_entries_this_disk;
    uint16_t num_entries;
    uint32_t cd_size;
    uint32_t cd_offset;
    uint16_t comment_len;
} ZipEndOfCentralDir;

typedef struct {
    uint32_t sig;
    uint16_t version_made;
    uint16_t version_needed;
    uint16_t flags;
    uint16_t compression;
    uint16_t mod_time;
    uint16_t mod_date;
    uint32_t crc32;
    uint32_t compressed_size;
    uint32_t uncompressed_size;
    uint16_t name_len;
    uint16_t extra_len;
    uint16_t comment_len;
    uint16_t disk_start;
    uint16_t internal_attr;
    uint32_t external_attr;
    uint32_t local_header_offset;
} ZipCentralDirEntry;
#pragma pack(pop)

uint8_t *jar_read_class(const char *jar_path, const char *class_name, uint32_t *out_len) {
    if (!jar_path || !class_name || !out_len) return NULL;

    FILE *f = fopen(jar_path, "rb");
    if (!f) return NULL;

    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long file_size_signed = ftell(f);
    if (file_size_signed < (long)ZIP_EOCD_MIN_SIZE) { fclose(f); return NULL; }
    uint64_t file_size = (uint64_t)file_size_signed;

    /* Read the last min(file_size, 22 + 65535) bytes once and scan backwards. */
    uint32_t search_len = (uint32_t)(file_size < (ZIP_EOCD_MIN_SIZE + ZIP_MAX_COMMENT)
        ? file_size : (ZIP_EOCD_MIN_SIZE + ZIP_MAX_COMMENT));
    uint8_t *tail = malloc(search_len);
    if (!tail) { fclose(f); return NULL; }
    if (fseek(f, (long)(file_size - search_len), SEEK_SET) != 0 ||
        fread(tail, 1, search_len, f) != search_len) {
        free(tail);
        fclose(f);
        return NULL;
    }

    ZipEndOfCentralDir eocd;
    int found = 0;
    for (long i = (long)search_len - (long)sizeof(ZipEndOfCentralDir); i >= 0; i--) {
        uint32_t sig;
        memcpy(&sig, tail + i, sizeof(sig));
        if (sig == ZIP_EOCD_SIG) {
            memcpy(&eocd, tail + i, sizeof(eocd));
            found = 1;
            break;
        }
    }
    free(tail);
    if (!found) { fclose(f); return NULL; }

    uint64_t cd_size = eocd.cd_size;
    uint64_t cd_offset = eocd.cd_offset;
    if (cd_offset > file_size || cd_size > file_size || cd_offset + cd_size > file_size) {
        fclose(f);
        return NULL;
    }

    uint8_t *cd = malloc((size_t)cd_size);
    if (!cd) { fclose(f); return NULL; }
    if (fseek(f, (long)cd_offset, SEEK_SET) != 0 || fread(cd, 1, (size_t)cd_size, f) != cd_size) {
        free(cd);
        fclose(f);
        return NULL;
    }

    size_t class_name_len = strlen(class_name);
    size_t pos = 0;
    while (pos + sizeof(ZipCentralDirEntry) <= cd_size) {
        ZipCentralDirEntry entry;
        memcpy(&entry, cd + pos, sizeof(entry));
        if (entry.sig != ZIP_CD_SIG) break;

        size_t name_len = entry.name_len;
        size_t record_len = sizeof(ZipCentralDirEntry) + name_len + entry.extra_len + entry.comment_len;
        if (record_len > cd_size - pos) break;

        const char *name = (const char *)(cd + pos + sizeof(ZipCentralDirEntry));
        if (name_len == class_name_len && memcmp(name, class_name, class_name_len) == 0) {
            uint64_t local_offset = entry.local_header_offset;
            if (local_offset > file_size || file_size - local_offset < 30) break;

            if (fseek(f, (long)local_offset + 26, SEEK_SET) != 0) break;
            uint16_t l_name_len = 0, l_extra_len = 0;
            if (fread(&l_name_len, 2, 1, f) != 1) break;
            if (fread(&l_extra_len, 2, 1, f) != 1) break;

            uint64_t data_offset = local_offset + 30 + l_name_len + l_extra_len;
            uint64_t comp_size = entry.compressed_size;
            uint64_t uncomp_size = entry.uncompressed_size;
            uint16_t comp_method = entry.compression;

            if (comp_method != 0 && comp_method != 8) break;
            if (comp_method == 0 && uncomp_size != comp_size) break;
            if (uncomp_size > MAX_CLASS_SIZE || comp_size > MAX_CLASS_SIZE) break;
            if (data_offset > file_size || comp_size > file_size - data_offset) break;

            uint8_t *comp_data = malloc((size_t)(comp_size > 0 ? comp_size : 1));
            if (!comp_data) break;
            if (fseek(f, (long)data_offset, SEEK_SET) != 0 ||
                fread(comp_data, 1, (size_t)comp_size, f) != comp_size) {
                free(comp_data);
                break;
            }

            if (comp_method == 0) {
                free(cd);
                fclose(f);
                *out_len = (uint32_t)uncomp_size;
                return comp_data;
            }

            uint8_t *result = malloc((size_t)(uncomp_size > 0 ? uncomp_size : 1));
            if (!result) {
                free(comp_data);
                break;
            }
            z_stream strm;
            memset(&strm, 0, sizeof(strm));
            strm.next_in = comp_data;
            strm.avail_in = (uInt)comp_size;
            strm.next_out = result;
            strm.avail_out = (uInt)uncomp_size;
            if (inflateInit2(&strm, -15) != Z_OK) {
                free(comp_data);
                free(result);
                break;
            }
            int ret = inflate(&strm, Z_FINISH);
            uLong total_out = strm.total_out;
            inflateEnd(&strm);
            free(comp_data);
            if (ret != Z_STREAM_END || total_out != uncomp_size) {
                free(result);
                break;
            }
            free(cd);
            fclose(f);
            *out_len = (uint32_t)uncomp_size;
            return result;
        }

        pos += record_len;
    }

    free(cd);
    fclose(f);
    return NULL;
}
