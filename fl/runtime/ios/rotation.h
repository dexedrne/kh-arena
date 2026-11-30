#ifndef KH_IOS_ROTATION_H
#define KH_IOS_ROTATION_H
#include <math.h>

/* runtime/ios/rotation.h : the two decisions the iOS shell makes about the screen's position, kept as plain functions so that a
 * Linux test can check them (tools/ios/rotation_test.c, run by tools/ios/test_rotation.sh).  ios_main.m is the only caller.
 *
 * 1. WHICH POSITIONS THE APP ACCEPTS.  Owner 2026-11-24: "upside down portrait still dont work ... works fine for days".  Done
 *    the way the Days port does it (khdays-ios src/tools/ios/Info.plist declares UIInterfaceOrientationPortraitUpsideDown;
 *    src/tools/ios/ios_main.m sets SDL_HINT_ORIENTATIONS "LandscapeLeft LandscapeRight Portrait PortraitUpsideDown"): the app
 *    DECLARES the position and iOS itself turns the interface.  The bits are UIInterfaceOrientationMask's (UIApplication.h,
 *    iOS 6+): the mask is 1 << the UIInterfaceOrientation value, with Portrait = 1, PortraitUpsideDown = 2, and
 *    LandscapeLeft = 4 / LandscapeRight = 3 (UIApplication.h: UIInterfaceOrientationLandscapeLeft equals
 *    UIDeviceOrientationLandscapeRight, and vice versa), so
 *        Portrait = 1 << 1 = 2,  PortraitUpsideDown = 1 << 2 = 4,  LandscapeRight = 1 << 3 = 8,  LandscapeLeft = 1 << 4 = 16,
 *        the two landscapes alone = 24, All = 30 (UIKit's AllButUpsideDown = 26, which is not what this app asks for: it also
 *        plays portrait).
 *    ios_main.m _Static_asserts every one of these against UIKit's own constants, so a UIKit that changed them would fail the
 *    build instead of the phone.
 *
 * 2. THE SAFE AREA in per mille of the screen's height (the game reads KHNMC_SAFE_TOP / _BOTTOM, runtime/aspect.c).  UIKit reports
 *    the window's insets in the INTERFACE's coordinate space, which is already turned to the position the phone is held in: in
 *    upside-down portrait the home indicator's inset is the interface's TOP, and the interface's top is the game's top, so the
 *    insets are passed through as given.  (The 2026-11-18..23 shell turned its own view and swapped them; the app never turns its
 *    view any more, so nothing is swapped.)  The result is clamped to 0..200: the range runtime/aspect.c accepts for these two
 *    numbers (portrait_number), so no device's inset can make the game's start fatal. */
#define KH_IOS_MASK_PORTRAIT 2u
#define KH_IOS_MASK_PORTRAIT_UPSIDE_DOWN 4u
#define KH_IOS_MASK_LANDSCAPE_RIGHT 8u
#define KH_IOS_MASK_LANDSCAPE_LEFT 16u
#define KH_IOS_MASK_LANDSCAPE (KH_IOS_MASK_LANDSCAPE_LEFT | KH_IOS_MASK_LANDSCAPE_RIGHT)
#define KH_IOS_MASK_ALL (KH_IOS_MASK_PORTRAIT | KH_IOS_MASK_PORTRAIT_UPSIDE_DOWN | KH_IOS_MASK_LANDSCAPE)

/* portrait: the app plays portrait positions (KH_IOS_PORTRAIT in ios_main.m); 0: the two landscapes only */
static inline unsigned kh_ios_supported_mask(int portrait) {
    return portrait ? KH_IOS_MASK_ALL : KH_IOS_MASK_LANDSCAPE;
}

/* inset_points of height_points in per mille, 0..200; 0 when the height is not a size (0, negative, NaN) or the inset is not one */
static inline int kh_ios_safe_per_mille(double inset_points, double height_points) {
    if (!(height_points > 0.0) || !(inset_points > 0.0)) return 0;
    double v = inset_points / height_points * 1000.0;
    if (!(v > 0.0)) return 0;                       /* NaN, should one ever arrive */
    if (v > 200.0) v = 200.0;
    return (int)lround(v);
}
#endif
