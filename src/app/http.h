// HTTP(S) GET đơn giản: Windows dùng WinHTTP (có sẵn trong Windows), Linux gọi curl.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace fba {

/** Tải nội dung nhỏ (JSON...). */
bool httpGet(const std::string& url, std::string& body, std::string& err);

/** Tải file lớn về path. progress(đã tải, tổng hoặc 0). cancel = huỷ. contentType trả về loại nội dung. */
bool httpDownload(const std::string& url, const std::string& path, const std::function<void(uint64_t, uint64_t)>& progress,
                  const std::atomic<bool>& cancel, std::string& err, std::string& contentType);

std::string urlEncode(const std::string& s);
/** Link Drive / id => link tải trực tiếp (giống Updater.directUrl bên Android). */
std::string driveDirectUrl(const std::string& idOrLink);
/** Lấy giá trị "key": ... trong JSON phẳng (chuỗi / số / true-false). */
std::string jsonValue(const std::string& json, const std::string& key);

}  // namespace fba
