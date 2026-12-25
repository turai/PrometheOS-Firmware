//! The flash image: the XBE packed (x86 filter, then LZMA), the boot bank with the
//! record that tells the oxos kernel where the XBE is (titles/title_flash.cpp of our
//! oxos patch), and the Modxo firmware in front.

use crate::layout::{Layout, BOOT_SIZE};
use liblzma::stream::{Action, Filters, LzmaOptions, Status, Stream};

const RECORD_AT: usize = 0x5F80;
const RECORD_END: usize = 0x5FE0;
const PAYLOAD_AT: usize = 0x6000;
/// The XBE header's initialization flags, and the one that keeps the XAPI start-up from
/// needing a formatted hard disk: without it the console reboots over and over when E: is not there.
const INIT_FLAGS_AT: usize = 0x124;
const NO_SETUP_HARD_DISK: u8 = 0x08;
const LZMA_SETTINGS: [(u32, u32, u32); 3] = [(4, 0, 0), (3, 0, 0), (3, 0, 2)];

pub struct Packed {
    pub data: Vec<u8>,
    pub size: usize,
    pub properties: u32,
}

pub fn pack(xbe: &[u8]) -> Result<Packed, String> {
    if !xbe.starts_with(b"XBEH") || xbe.len() < 0x178 {
        return Err("not an XBE".into());
    }
    let mut xbe = xbe.to_vec();
    xbe[INIT_FLAGS_AT] |= NO_SETUP_HARD_DISK;
    let mut best: Option<Packed> = None;
    for (lc, lp, pb) in LZMA_SETTINGS {
        let data = compress(&xbe, lc, lp, pb).map_err(|e| format!("LZMA: {e}"))?;
        if best.as_ref().map_or(true, |b| data.len() < b.data.len()) {
            best = Some(Packed { data, size: xbe.len(), properties: lc | lp << 8 | pb << 16 });
        }
    }
    Ok(best.unwrap())
}

fn compress(data: &[u8], lc: u32, lp: u32, pb: u32) -> Result<Vec<u8>, liblzma::stream::Error> {
    let mut options = LzmaOptions::new_preset(9 | liblzma::stream::PRESET_EXTREME)?;
    options.dict_size(1 << 24).literal_context_bits(lc).literal_position_bits(lp).position_bits(pb);
    let mut filters = Filters::new();
    filters.x86().lzma1(&options);
    let mut stream = Stream::new_raw_encoder(&filters)?;
    let mut out = Vec::with_capacity(data.len() + data.len() / 2 + 4096);
    loop {
        let at = stream.total_in() as usize;
        if let Status::StreamEnd = stream.process_vec(&data[at..], &mut out, Action::Finish)? {
            return Ok(out);
        }
        out.reserve(1 << 16);
    }
}

pub fn build(layout: &Layout, boot: &[u8], packed: &Packed, modxo: Option<&[u8]>) -> Result<Vec<u8>, String> {
    if boot.len() != BOOT_SIZE || boot[PAYLOAD_AT..PAYLOAD_AT + 4] != *b"OXKP" {
        return Err("the boot bank is not a 256K oxos image".into());
    }
    if boot[RECORD_AT..RECORD_END].iter().any(|b| *b != 0xFF && *b != 0) {
        return Err("the boot loader reaches into the place of the XBE's record".into());
    }
    if packed.data.len() > layout.capacity() {
        return Err(format!(
            "the packed XBE is {} bytes too large: {} of {}",
            packed.data.len() - layout.capacity(),
            packed.data.len(),
            layout.capacity()
        ));
    }
    let mut flash = vec![0xFF; layout.size];
    let mut rest = &packed.data[..];
    for p in layout.pieces {
        let (now, later) = rest.split_at(rest.len().min(p.length));
        flash[p.flash..p.flash + now.len()].copy_from_slice(now);
        rest = later;
    }
    flash[layout.boot..layout.boot + BOOT_SIZE].copy_from_slice(boot);
    let record = record(layout, packed);
    let at = layout.boot + RECORD_AT;
    flash[at..at + record.len()].copy_from_slice(&record);
    if let Some(modxo) = modxo {
        if layout.name != "modxo" {
            return Err(format!("{} takes no Modxo firmware", layout.name));
        }
        if modxo.len() > layout.boot {
            return Err(format!("the Modxo firmware is too large: {} of {} bytes", modxo.len(), layout.boot));
        }
        flash[..modxo.len()].copy_from_slice(modxo);
    }
    Ok(flash)
}

fn record(layout: &Layout, packed: &Packed) -> Vec<u8> {
    let mut words = vec![
        u32::from_le_bytes(*b"OXFL"),
        packed.size as u32,
        packed.data.len() as u32,
        crc32(&packed.data),
        packed.properties,
        layout.port as u32 | (layout.boot_bank as u32) << 16,
        layout.pieces.len() as u32,
    ];
    for p in layout.pieces {
        words.extend([p.window as u32, p.length as u32, p.bank as u32]);
    }
    let bytes: Vec<u8> = words.iter().flat_map(|w| w.to_le_bytes()).collect();
    assert!(bytes.len() <= RECORD_END - RECORD_AT);
    bytes
}

pub fn crc32(data: &[u8]) -> u32 {
    !data.iter().fold(!0u32, |crc, b| (0..8).fold(crc ^ *b as u32, |c, _| c >> 1 ^ (0xEDB88320 & (!(c & 1)).wrapping_add(1))))
}

/// The image as UF2 blocks for a flash that starts at `base`; blocks of 0xFF only are left out.
pub fn uf2(flash: &[u8], base: u32, family: u32) -> Vec<u8> {
    let blocks: Vec<_> = flash.chunks(256).enumerate().filter(|(_, d)| d.iter().any(|b| *b != 0xFF)).collect();
    let mut out = Vec::with_capacity(blocks.len() * 512);
    for (number, (index, data)) in blocks.iter().enumerate() {
        let header = [
            0x0A324655,
            0x9E5D5157,
            0x2000, // a family ID follows
            base + (*index * 256) as u32,
            256,
            number as u32,
            blocks.len() as u32,
            family,
        ];
        let start = out.len();
        out.extend(header.iter().flat_map(|w| w.to_le_bytes()));
        out.extend_from_slice(data);
        out.resize(start + 508, 0);
        out.extend(0x0AB16F30u32.to_le_bytes());
    }
    out
}

/// Adds the blocks of another UF2 file, for flash behind the image, and numbers them all as one file: a board restarts after a file's last block.
pub fn uf2_add(uf2: &mut Vec<u8>, other: &[u8], behind: u32, family: u32) -> Result<(), String> {
    let word = |block: &[u8], at: usize| u32::from_le_bytes(block[at..at + 4].try_into().unwrap());
    if other.is_empty() || other.len() % 512 != 0 {
        return Err("the radio firmware is not a UF2 file".into());
    }
    for block in other.chunks(512) {
        if word(block, 0) != 0x0A324655 || word(block, 4) != 0x9E5D5157 || word(block, 508) != 0x0AB16F30 {
            return Err("the radio firmware is not a UF2 file".into());
        }
        if word(block, 28) != family || word(block, 12) < behind {
            return Err("the radio firmware is for another chip, or overlaps the image".into());
        }
    }
    uf2.extend_from_slice(other);
    let count = (uf2.len() / 512) as u32;
    for (number, block) in uf2.chunks_mut(512).enumerate() {
        block[20..24].copy_from_slice(&(number as u32).to_le_bytes());
        block[24..28].copy_from_slice(&count.to_le_bytes());
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    #[test]
    fn uf2_files_become_one() {
        let mut all = uf2(&[1; 1024], 0x10000000, 7);
        let radio = uf2(&[2; 512], 0x10000400, 7);
        assert!(uf2_add(&mut all.clone(), &radio, 0x10000401, 7).is_err());
        assert!(uf2_add(&mut all.clone(), &radio, 0x10000400, 8).is_err());
        assert!(uf2_add(&mut all.clone(), &radio[..600], 0x10000400, 7).is_err());
        uf2_add(&mut all, &radio, 0x10000400, 7).unwrap();
        let blocks: Vec<_> = all.chunks(512).map(|b| (b[13], b[20], b[24], b[32])).collect();
        assert_eq!(blocks, [(0, 0, 6, 1), (1, 1, 6, 1), (2, 2, 6, 1), (3, 3, 6, 1), (4, 4, 6, 2), (5, 5, 6, 2)]);
    }

    use super::*;

    #[test]
    fn crc_is_the_usual_one() {
        assert_eq!(crc32(b"123456789"), 0xCBF43926);
    }

    #[test]
    fn uf2_blocks() {
        let mut flash = vec![0xFF; 1024];
        flash[600] = 1;
        let u = uf2(&flash, 0x10000000, 0xE48BFF56);
        assert_eq!(u.len(), 512);
        assert_eq!(u[12..16], 0x10000200u32.to_le_bytes());
        assert_eq!(u[32 + 88], 1);
    }
}
