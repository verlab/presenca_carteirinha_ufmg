#include "storage/sd_write.h"

bool sd_write_confirm(File& f, size_t size) {
    if (!f) return false;
    f.flush();  // fflush + fsync; File drops both results, hence the size check
    return f.size() == size;
}

bool sd_write_all(File& f, const uint8_t* data, size_t len) {
    if (!f || (!data && len)) return false;
    const size_t before = f.size();
    if (len && f.write(data, len) != len) return false;
    return sd_write_confirm(f, before + len);
}
