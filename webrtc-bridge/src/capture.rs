pub struct RgbFrame {
    pub width: usize,
    pub height: usize,
    pub rgb: Vec<u8>,
}

pub fn even_dim(v: u32) -> usize {
    let clamped = v.max(16);
    ((clamped / 2) * 2) as usize
}

/// Fast sampled mean brightness (0..255) for capture diagnostics.
pub fn mean_luma(rgb: &[u8]) -> u8 {
    let px_count = rgb.len() / 3;
    if px_count == 0 {
        return 0;
    }
    let step = (px_count / 1024).max(1);
    let mut sum: u64 = 0;
    let mut samples: u64 = 0;
    let mut i = 0;
    while i < px_count {
        let p = i * 3;
        let r = rgb[p] as u64;
        let g = rgb[p + 1] as u64;
        let b = rgb[p + 2] as u64;
        sum += (r * 299 + g * 587 + b * 114) / 1000;
        samples += 1;
        i += step;
    }
    (sum / samples.max(1)) as u8
}

/// Returns the active video source label for diagnostics and `/health`.
pub fn describe_video_source(force_test_pattern: bool) -> &'static str {
    if force_test_pattern {
        "test-pattern"
    } else if cfg!(windows) {
        "windows-gdi"
    } else {
        "test-pattern"
    }
}

/// Captures a frame from the primary Windows desktop via GDI when available,
/// falling back cleanly to the animated Luar Play test card on headless CI or Linux.
pub fn capture_frame(
    width: usize,
    height: usize,
    frame_idx: u64,
    force_test_pattern: bool,
) -> (RgbFrame, &'static str) {
    #[cfg(windows)]
    if !force_test_pattern {
        if let Some(frame) = capture_desktop_rgb(width, height) {
            return (frame, "windows-gdi");
        }
    }

    let _ = force_test_pattern;
    (generate_test_card_rgb(width, height, frame_idx), "test-pattern")
}

#[cfg(windows)]
fn capture_desktop_rgb(dst_w: usize, dst_h: usize) -> Option<RgbFrame> {
    use windows_sys::Win32::Graphics::Gdi::{
        CreateCompatibleBitmap, CreateCompatibleDC, DeleteDC, DeleteObject, GetDC, GetDIBits,
        GetDeviceCaps, ReleaseDC, SelectObject, SetStretchBltMode, StretchBlt, BITMAPINFO,
        BITMAPINFOHEADER, BI_RGB, DIB_RGB_COLORS, HALFTONE, RGBQUAD, SRCCOPY,
    };
    use windows_sys::Win32::UI::WindowsAndMessaging::{GetSystemMetrics, SM_CXSCREEN, SM_CYSCREEN};

    const DESKTOPHORZRES: i32 = 118;
    const DESKTOPVERTRES: i32 = 117;

    unsafe {
        let screen_dc = GetDC(std::ptr::null_mut());
        if screen_dc.is_null() {
            return None;
        }

        let mut src_w = GetDeviceCaps(screen_dc, DESKTOPHORZRES);
        let mut src_h = GetDeviceCaps(screen_dc, DESKTOPVERTRES);
        if src_w <= 0 || src_h <= 0 {
            src_w = GetSystemMetrics(SM_CXSCREEN);
            src_h = GetSystemMetrics(SM_CYSCREEN);
        }
        if src_w <= 0 || src_h <= 0 {
            ReleaseDC(std::ptr::null_mut(), screen_dc);
            return None;
        }

        let mem_dc = CreateCompatibleDC(screen_dc);
        if mem_dc.is_null() {
            ReleaseDC(std::ptr::null_mut(), screen_dc);
            return None;
        }

        let bitmap = CreateCompatibleBitmap(screen_dc, dst_w as i32, dst_h as i32);
        if bitmap.is_null() {
            DeleteDC(mem_dc);
            ReleaseDC(std::ptr::null_mut(), screen_dc);
            return None;
        }

        let old_obj = SelectObject(mem_dc, bitmap);
        SetStretchBltMode(mem_dc, HALFTONE);
        let ok = StretchBlt(
            mem_dc,
            0,
            0,
            dst_w as i32,
            dst_h as i32,
            screen_dc,
            0,
            0,
            src_w,
            src_h,
            SRCCOPY,
        );

        // CRITICAL Win32 GDI rule: unselect the bitmap from mem_dc BEFORE calling GetDIBits!
        SelectObject(mem_dc, old_obj);

        let mut bgra = vec![0u8; dst_w * dst_h * 4];
        let copied = if ok != 0 {
            let mut bi = BITMAPINFO {
                bmiHeader: BITMAPINFOHEADER {
                    biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32,
                    biWidth: dst_w as i32,
                    biHeight: -(dst_h as i32), // top-down DIB
                    biPlanes: 1,
                    biBitCount: 32,
                    biCompression: BI_RGB,
                    biSizeImage: 0,
                    biXPelsPerMeter: 0,
                    biYPelsPerMeter: 0,
                    biClrUsed: 0,
                    biClrImportant: 0,
                },
                bmiColors: [RGBQUAD {
                    rgbBlue: 0,
                    rgbGreen: 0,
                    rgbRed: 0,
                    rgbReserved: 0,
                }; 1],
            };
            GetDIBits(
                mem_dc,
                bitmap,
                0,
                dst_h as u32,
                bgra.as_mut_ptr() as *mut _,
                &mut bi,
                DIB_RGB_COLORS,
            )
        } else {
            0
        };

        DeleteObject(bitmap);
        DeleteDC(mem_dc);
        ReleaseDC(std::ptr::null_mut(), screen_dc);

        if copied == 0 {
            return None;
        }

        let mut rgb = vec![0u8; dst_w * dst_h * 3];
        for (src, dst) in bgra.chunks_exact(4).zip(rgb.chunks_exact_mut(3)) {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
        }
        Some(RgbFrame {
            width: dst_w,
            height: dst_h,
            rgb,
        })
    }
}

/// Animated Luar Play test card (dark navy + cyan/emerald moving bar) for Linux/headless fallback.
pub fn generate_test_card_rgb(width: usize, height: usize, frame_idx: u64) -> RgbFrame {
    let mut rgb = vec![0u8; width * height * 3];
    let bar_x = ((frame_idx as usize) * 8) % width;
    let bars: [(u8, u8, u8); 6] = [
        (53, 214, 232),  // Luar cyan
        (39, 197, 139),  // ok emerald
        (245, 166, 35),  // warn amber
        (255, 107, 125), // danger coral
        (18, 32, 46),    // surface navy
        (11, 17, 24),    // bg deep
    ];

    for y in 0..height {
        let row_offset = y * width * 3;
        let in_palette_band = y >= height / 6 && y < height / 3;
        let pulse = ((frame_idx as usize + y / 4) % 64) as u8;
        for x in 0..width {
            let idx = row_offset + x * 3;
            let (mut r, mut g, mut b) = if in_palette_band {
                bars[(x * bars.len()) / width]
            } else {
                let grid = (x % 48 == 0) || (y % 48 == 0);
                if grid {
                    (28, 52, 67)
                } else {
                    (11, 17 + (pulse / 6), 24 + (pulse / 4))
                }
            };

            let dist = if x >= bar_x { x - bar_x } else { bar_x - x };
            if dist < 12 {
                r = 53;
                g = 214;
                b = 232;
            }
            rgb[idx] = r;
            rgb[idx + 1] = g;
            rgb[idx + 2] = b;
        }
    }

    RgbFrame { width, height, rgb }
}

/// Converts packed RGB24 into planar BT.601 YUV420 (I420).
/// Expects even width and height.
pub fn rgb_to_yuv420(rgb: &[u8], width: usize, height: usize) -> Vec<u8> {
    let w = (width / 2) * 2;
    let h = (height / 2) * 2;
    let y_len = w * h;
    let uv_len = (w / 2) * (h / 2);
    let mut yuv = vec![0u8; y_len + uv_len * 2];

    for y in 0..h {
        for x in 0..w {
            let p = (y * width + x) * 3;
            let r = rgb[p] as i32;
            let g = rgb[p + 1] as i32;
            let b = rgb[p + 2] as i32;

            let y_val = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16;
            yuv[y * w + x] = y_val.clamp(0, 255) as u8;

            if (x & 1) == 0 && (y & 1) == 0 {
                let u_val = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128;
                let v_val = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;
                let uv_idx = (y / 2) * (w / 2) + (x / 2);
                yuv[y_len + uv_idx] = u_val.clamp(0, 255) as u8;
                yuv[y_len + uv_len + uv_idx] = v_val.clamp(0, 255) as u8;
            }
        }
    }

    yuv
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn i420_size_and_luma_bounds() {
        let w = 16;
        let h = 16;
        let black = vec![0u8; w * h * 3];
        let yuv_black = rgb_to_yuv420(&black, w, h);
        assert_eq!(yuv_black.len(), w * h * 3 / 2);
        assert_eq!(yuv_black[0], 16);
        assert_eq!(yuv_black[w * h], 128);
        assert_eq!(mean_luma(&black), 0);

        let white = vec![255u8; w * h * 3];
        let yuv_white = rgb_to_yuv420(&white, w, h);
        assert_eq!(yuv_white.len(), w * h * 3 / 2);
        assert_eq!(yuv_white[0], 235);
        assert_eq!(mean_luma(&white), 255);
    }

    #[test]
    fn test_card_changes_across_frames() {
        let f0 = generate_test_card_rgb(64, 48, 0);
        let f1 = generate_test_card_rgb(64, 48, 3);
        assert_eq!(f0.rgb.len(), 64 * 48 * 3);
        assert_ne!(f0.rgb, f1.rgb);
        assert!(mean_luma(&f0.rgb) > 0);
    }
}
