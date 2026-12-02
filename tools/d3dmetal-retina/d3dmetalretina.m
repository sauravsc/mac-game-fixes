// d3dmetal-retina: lets CrossOver's D3DMetal backend render and present above point size in a
// Retina bottle (RetinaMode=y).
//
// CrossOver's libd3dshared.dylib sizes D3DMetal's swapchain and CAMetalLayer from AppKit sizes,
// which are in points (1440x932 on a 13" Air). The game is told 2880x1864, but D3DMetal resizes
// the swapchain to 1440x932 and macOS scales that up, so the picture is soft and text is jagged.
// This library wraps libd3dshared (it re-exports the real one) and, only for calls coming from
// libd3dshared or D3DMetal:
//   - -[NSView frame] and -[NSScreen frame] are multiplied by the scale, so the swapchain is
//     created at that size;
//   - -[CAMetalLayer setDrawableSize:] gets point sizes multiplied too, and the layer's
//     contentsScale set to match, so macOS shows the drawable 1:1 (or scales it smoothly).
// The scale is the screen's backing scale (2) unless D3DMETALRETINA_SCALE is set. A value
// between 1 and 2, e.g. 1.5, renders at that fraction of the pixel size (2160x1398) for speed.
//
// CrossOver's wine script sets CX_APPLEGPTK_LIBD3DSHARED_PATH itself, after the bottle's
// environment, so pass it through CX_ENV (which the script applies last):
//   CX_ENV="CX_APPLEGPTK_LIBD3DSHARED_PATH='/path/to/libd3dmetalretina.dylib'"
// D3DMETALRETINA_LOG=<file> logs each resize.
#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static IMP orig_setDrawableSize, orig_frame, orig_screen_frame;
static const void *shared_base;   // load address of the real libd3dshared
static FILE *logf_;

static CGFloat backing_scale(void)
{
    const char *e = getenv("D3DMETALRETINA_SCALE");
    if (e && atof(e) > 0) return atof(e);
    CGFloat s = 1;
    for (NSScreen *scr in NSScreen.screens) if (scr.backingScaleFactor > s) s = scr.backingScaleFactor;
    return s;
}

static CGFloat scale_;
static CGFloat max_points_width;   // widest screen, in points

static int from_shared(void *ra)
{
    Dl_info info;
    return shared_base && dladdr(ra, &info) && info.dli_fbase == shared_base;
}

// calls from libd3dshared or from D3DMetal itself
static const void *d3dmetal_base;
static int from_d3d(void *ra)
{
    Dl_info info;
    if (!dladdr(ra, &info)) return 0;
    if (info.dli_fbase == shared_base) return 1;
    if (!d3dmetal_base && info.dli_fname && strstr(info.dli_fname, "D3DMetal.framework/")) d3dmetal_base = info.dli_fbase;
    return d3dmetal_base && info.dli_fbase == d3dmetal_base;
}

static NSRect my_screen_frame(NSScreen *self, SEL _cmd)
{
    NSRect r = ((NSRect (*)(id, SEL))orig_screen_frame)(self, _cmd);
    if (scale_ > 1 && from_d3d(__builtin_return_address(0))) {
        if (logf_) { fprintf(logf_, "screen frame %.0fx%.0f -> x%.0f\n", r.size.width, r.size.height, scale_); fflush(logf_); }
        r.origin.x *= scale_; r.origin.y *= scale_; r.size.width *= scale_; r.size.height *= scale_;
    }
    return r;
}

// libd3dshared reads the view's frame to size the swapchain: report it in pixels.
static NSRect my_frame(NSView *self, SEL _cmd)
{
    NSRect r = ((NSRect (*)(id, SEL))orig_frame)(self, _cmd);
    if (scale_ > 1 && from_d3d(__builtin_return_address(0))) {
        if (logf_) { fprintf(logf_, "frame %.0fx%.0f -> %.0fx%.0f\n", r.size.width, r.size.height, r.size.width * scale_, r.size.height * scale_); fflush(logf_); }
        r.size.width *= scale_; r.size.height *= scale_;
    }
    return r;
}

static void my_setDrawableSize(CAMetalLayer *self, SEL _cmd, CGSize size)
{
    if (scale_ > 1 && from_shared(__builtin_return_address(0))) {
        CGSize in = size;
        // sizes that fit the screen in points are in points; larger ones are already pixels
        if (size.width <= max_points_width + 0.5) { size.width *= scale_; size.height *= scale_; }
        if (self.contentsScale != scale_) self.contentsScale = scale_;
        if (logf_) { fprintf(logf_, "setDrawableSize %.0fx%.0f -> %.0fx%.0f\n", in.width, in.height, size.width, size.height); fflush(logf_); }
    }
    ((void (*)(id, SEL, CGSize))orig_setDrawableSize)(self, _cmd, size);
}

__attribute__((constructor)) static void init(void)
{
    const char *lp = getenv("D3DMETALRETINA_LOG");
    if (lp) logf_ = fopen(lp, "a");
    // the real library is linked with -reexport_library, so it is already loaded
    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char *n = _dyld_get_image_name(i);
        if (strstr(n, "apple_gptk/external/libd3dshared.dylib")) { shared_base = _dyld_get_image_header(i); break; }
    }
    scale_ = backing_scale();
    for (NSScreen *scr in NSScreen.screens) if (scr.frame.size.width > max_points_width) max_points_width = scr.frame.size.width;
    Method m = class_getInstanceMethod([CAMetalLayer class], @selector(setDrawableSize:));
    if (m) orig_setDrawableSize = method_setImplementation(m, (IMP)my_setDrawableSize);
    Method f = class_getInstanceMethod([NSView class], @selector(frame));
    if (f) orig_frame = method_setImplementation(f, (IMP)my_frame);
    Method sf = class_getInstanceMethod([NSScreen class], @selector(frame));
    if (sf) orig_screen_frame = method_setImplementation(sf, (IMP)my_screen_frame);
    if (logf_) { fprintf(logf_, "d3dmetalretina loaded, libd3dshared at %p, scale %.1f, hooks %s/%s\n", shared_base, scale_, m ? "on" : "off", f ? "on" : "off"); fflush(logf_); }
}
