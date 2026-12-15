//! Digamma menu style for the first frame. SPDX-License-Identifier: GPL-3.0-only
use super::player::{HEIGHT, WIDTH};
use crate::phone_screen::PhoneApp;
use std::io::Read;
use windows::Win32::{
    Foundation::{E_INVALIDARG, RPC_E_CHANGED_MODE},
    Graphics::Imaging::{
        CLSID_WICImagingFactory, CLSID_WICPngDecoder, GUID_WICPixelFormat32bppBGRA,
        IWICBitmapDecoder, IWICImagingFactory,
        WICConvertBitmapSource, WICDecodeMetadataCacheOnDemand,
    },
    System::Com::{CLSCTX_INPROC_SERVER, COINIT_MULTITHREADED, CoCreateInstance, CoInitializeEx, CoUninitialize},
};

const IPHONE: usize = 0;
const MENU_STYLE: usize = 6; // pc/ui.h, independent of the controller skin at byte 0
// Stable menu_style IDs in pc/ui.h. Only the chosen PNG is decoded.
static ART: [&[u8]; 8] = [
    include_bytes!("../../assets/intro/iphone.png"),
    include_bytes!("../../assets/intro/iphone-dark.png"),
    include_bytes!("../../assets/intro/liquid-glass.png"),
    include_bytes!("../../assets/intro/liquid-glass-dark.png"),
    include_bytes!("../../assets/intro/golden-hour.png"),
    include_bytes!("../../assets/intro/vice-pink.png"),
    include_bytes!("../../assets/intro/golden-hour-dark.png"),
    include_bytes!("../../assets/intro/vice-pink-dark.png"),
];

pub(super) fn current() -> usize {
    let Some(player) = super::player::player_path(PhoneApp::Digamma) else { return IPHONE };
    std::fs::File::open(player.with_file_name("preferences.bin"))
        .map(read_style)
        .unwrap_or(IPHONE)
}

fn read_style(reader: impl Read) -> usize {
    // Mirror pc/player.c. Custom profiles append a version byte followed
    // by an aligned 260-unit UTF-16 name. Read one extra byte to detect oversize.
    let mut bytes = Vec::new();
    if reader.take(533).read_to_end(&mut bytes).is_err() { return IPHONE; }
    match bytes.len() {
        6 => return IPHONE, // Legacy profile predating menu styles.
        7 | 8 | 10 => {}
        528 if bytes[7] == 1 => {}
        530 if bytes[8] == 2 => {}
        532 if bytes[10] == 3 => {}
        _ => return IPHONE,
    }
    let style = bytes[MENU_STYLE] as usize;
    if style < ART.len() { style } else { IPHONE }
}

pub(super) fn frame(style: usize) -> windows::core::Result<Vec<u8>> {
    struct ComGuard;
    impl Drop for ComGuard {
        fn drop(&mut self) {
            // SAFETY: one guard per successful initialization on this worker.
            unsafe { CoUninitialize() }
        }
    }

    // SAFETY: the worker owns these interfaces and drops them before the guard.
    // The read-only memory stream is backed by static, embedded PNG data.
    unsafe {
        let _com = match CoInitializeEx(None, COINIT_MULTITHREADED) {
            RPC_E_CHANGED_MODE => None, // Reuse the worker's existing apartment.
            status => {
                status.ok()?;
                Some(ComGuard)
            }
        };
        let factory: IWICImagingFactory =
            CoCreateInstance(&CLSID_WICImagingFactory, None, CLSCTX_INPROC_SERVER)?;
        let stream = factory.CreateStream()?;
        stream.InitializeFromMemory(ART.get(style).copied().unwrap_or(ART[IPHONE]))?;
        let decoder: IWICBitmapDecoder =
            CoCreateInstance(&CLSID_WICPngDecoder, None, CLSCTX_INPROC_SERVER)?;
        decoder.Initialize(&stream, WICDecodeMetadataCacheOnDemand)?;
        let image = decoder.GetFrame(0)?;
        let (mut w, mut h) = (0, 0);
        image.GetSize(&mut w, &mut h)?;
        if (w, h) != (WIDTH, HEIGHT) {
            return Err(windows::core::Error::from_hresult(E_INVALIDARG));
        }
        let bgra = WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA, &image)?;
        let mut pixels = vec![0u8; (WIDTH * HEIGHT * 4) as usize];
        bgra.CopyPixels(std::ptr::null(), WIDTH * 4, &mut pixels)?;
        Ok(pixels)
    }
}

#[test]
fn each_intro_decodes_to_a_distinct_native_frame() {
    use std::hash::{DefaultHasher, Hash, Hasher};
    let mut seen = std::collections::HashSet::new();
    for style in 0..ART.len() {
        let pixels = frame(style).unwrap();
        assert_eq!(pixels.len(), 864 * 1536 * 4);
        assert!(pixels.chunks_exact(4).all(|px| px[3] == 255));
        let mut hash = DefaultHasher::new();
        pixels.hash(&mut hash);
        assert!(seen.insert(hash.finish()), "duplicate intro at style {style}");
        if style == IPHONE {
            assert!(frame(usize::MAX).unwrap() == pixels);
        }
    }
}

#[test]
fn reads_all_menu_styles_in_builtin_and_custom_profiles() {
    for style in 0u8..8 {
        for (size, version) in [
            (7, None), (8, None), (10, None),
            (528, Some((7, 1))), (530, Some((8, 2))), (532, Some((10, 3))),
        ] {
            let mut data = vec![0; size];
            data[0] = (style + 1) % 8;
            data[6] = style;
            if let Some((offset, number)) = version { data[offset] = number; }
            assert_eq!(read_style(&data[..]), style as usize);
        }
    }
}

#[test]
fn old_or_unrecognized_profiles_default_to_iphone() {
    for size in [0, 5, 6, 9, 11, 527, 528, 529, 530, 531, 532, 533, 1024] {
        assert_eq!(read_style(&vec![7u8; size][..]), IPHONE);
    }
    assert_eq!(read_style(&[8u8; 10][..]), IPHONE);
    assert_eq!(read_style(&[255u8; 7][..]), IPHONE);
}
