// Phần riêng iOS: đường dẫn thư mục app + HTTP (NSURLSession). Bản Windows dùng WinHTTP, Linux gọi curl (iOS không có popen).
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>

#include <atomic>
#include <cstdio>
#include <functional>
#include <string>

#include "../app/http.h"
#include "../app/util.h"

namespace fba {

std::string exeDir() {
    @autoreleasepool {
        NSString* p = [[NSBundle mainBundle] resourcePath];
        return p ? std::string([p UTF8String]) : std::string(".");
    }
}

std::string docsDir() {
    @autoreleasepool {
        NSArray* a = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory, NSUserDomainMask, YES);
        NSString* p = a.count ? a[0] : NSTemporaryDirectory();
        return std::string([p UTF8String]);
    }
}

}  // namespace fba

// ---------------------------------------------------------------- tải file: ghi dần ra đĩa, báo tiến độ, huỷ được
@interface FbaDl : NSObject <NSURLSessionDataDelegate>
@property(nonatomic) FILE* file;
@property(nonatomic) uint64_t got;
@property(nonatomic) uint64_t total;
@property(nonatomic) NSInteger status;
@property(nonatomic, copy) NSString* ctype;
@property(nonatomic, copy) NSString* error;
@property(nonatomic) dispatch_semaphore_t done;
@property(nonatomic) const std::function<void(uint64_t, uint64_t)>* progress;
@property(nonatomic) const std::atomic<bool>* cancel;
@end

@implementation FbaDl
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveResponse:(NSURLResponse*)r
    completionHandler:(void (^)(NSURLSessionResponseDisposition))h {
    if ([r isKindOfClass:[NSHTTPURLResponse class]]) self.status = ((NSHTTPURLResponse*)r).statusCode;
    self.ctype = r.MIMEType ?: @"";
    self.total = r.expectedContentLength > 0 ? (uint64_t)r.expectedContentLength : 0;
    h(NSURLSessionResponseAllow);
}
- (void)URLSession:(NSURLSession*)s dataTask:(NSURLSessionDataTask*)t didReceiveData:(NSData*)d {
    if (self.cancel && self.cancel->load()) { [t cancel]; return; }
    [d enumerateByteRangesUsingBlock:^(const void* bytes, NSRange range, BOOL* stop) {
        (void)stop;
        if (self.file) fwrite(bytes, 1, range.length, self.file);
    }];
    self.got += d.length;
    if (self.progress && *self.progress) (*self.progress)(self.got, self.total);
}
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t didCompleteWithError:(NSError*)e {
    if (e) self.error = e.localizedDescription ?: @"Lỗi mạng";
    dispatch_semaphore_signal(self.done);
}
@end

namespace fba {

static NSMutableURLRequest* makeReq(const std::string& url, double timeout) {
    NSURL* u = [NSURL URLWithString:[NSString stringWithUTF8String:url.c_str()]];
    if (!u) return nil;
    NSMutableURLRequest* r = [NSMutableURLRequest requestWithURL:u cachePolicy:NSURLRequestReloadIgnoringLocalCacheData timeoutInterval:timeout];
    [r setValue:@"FBAOnline" forHTTPHeaderField:@"User-Agent"];
    return r;
}

bool httpGet(const std::string& url, std::string& body, std::string& err) {
    @autoreleasepool {
        NSMutableURLRequest* r = makeReq(url, 30);
        if (!r) { err = "Địa chỉ sai"; return false; }
        __block NSData* data = nil;
        __block NSString* e = nil;
        __block NSInteger code = 0;
        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        NSURLSessionDataTask* t = [[NSURLSession sharedSession] dataTaskWithRequest:r
            completionHandler:^(NSData* d, NSURLResponse* resp, NSError* er) {
                data = d;
                if ([resp isKindOfClass:[NSHTTPURLResponse class]]) code = ((NSHTTPURLResponse*)resp).statusCode;
                if (er) e = er.localizedDescription ?: @"Lỗi mạng";
                dispatch_semaphore_signal(sem);
            }];
        [t resume];
        dispatch_semaphore_wait(sem, DISPATCH_TIME_FOREVER);
        if (e) { err = std::string("Lỗi mạng: ") + [e UTF8String]; return false; }
        if (code >= 400) { err = "Máy chủ trả lỗi " + std::to_string((int)code); return false; }
        body.assign(data ? (const char*)data.bytes : "", data ? data.length : 0);
        return true;
    }
}

bool httpDownload(const std::string& url, const std::string& path, const std::function<void(uint64_t, uint64_t)>& progress,
                  const std::atomic<bool>& cancel, std::string& err, std::string& contentType) {
    @autoreleasepool {
        NSMutableURLRequest* r = makeReq(url, 60);
        if (!r) { err = "Địa chỉ sai"; return false; }
        FILE* f = fopen(path.c_str(), "wb");
        if (!f) { err = "Không ghi được " + path; return false; }
        FbaDl* dl = [FbaDl new];
        dl.file = f; dl.done = dispatch_semaphore_create(0);
        dl.progress = &progress; dl.cancel = &cancel;
        NSURLSessionConfiguration* cfg = [NSURLSessionConfiguration ephemeralSessionConfiguration];
        cfg.timeoutIntervalForRequest = 60;
        NSURLSession* s = [NSURLSession sessionWithConfiguration:cfg delegate:dl delegateQueue:nil];
        [[s dataTaskWithRequest:r] resume];
        dispatch_semaphore_wait(dl.done, DISPATCH_TIME_FOREVER);
        [s finishTasksAndInvalidate];
        fclose(f);
        contentType = dl.ctype ? std::string([dl.ctype UTF8String]) : "";
        if (cancel.load()) { err = "Đã huỷ"; return false; }
        if (dl.error) { err = std::string("Lỗi mạng: ") + [dl.error UTF8String]; return false; }
        if (dl.status >= 400) { err = "Máy chủ trả lỗi " + std::to_string((int)dl.status); return false; }
        return true;
    }
}

/** Mở đường link bằng Safari (nút ủng hộ / liên hệ…). */
void iosOpenUrl(const std::string& url) {
    NSString* s = [NSString stringWithUTF8String:url.c_str()];
    NSURL* u = s ? [NSURL URLWithString:s] : nil;
    if (!u) return;
    dispatch_async(dispatch_get_main_queue(), ^{ [[UIApplication sharedApplication] openURL:u options:@{} completionHandler:nil]; });
}

/** Giữ màn hình sáng khi đang chơi. */
void iosKeepAwake(bool on) {
    dispatch_async(dispatch_get_main_queue(), ^{ [UIApplication sharedApplication].idleTimerDisabled = on ? YES : NO; });
}

}  // namespace fba
