//! Where each modchip keeps the boot bank and the packed XBE, and how the boot
//! loader makes the XBE visible: the bank numbers of PrometheOSXbe/globalDefines.h.

pub const KB: usize = 1024;
pub const BOOT_SIZE: usize = 256 * KB;

/// A stretch of the packed XBE: where it is in the flash, and the bank register
/// value and offset in the LPC window at which the console sees it.
pub struct Piece {
    pub flash: usize,
    pub length: usize,
    pub bank: u8,
    pub window: usize,
}

pub struct Layout {
    pub name: &'static str,
    pub size: usize,
    pub boot: usize,
    /// The bank register's I/O port, 0 when the whole flash is always visible.
    pub port: u16,
    pub boot_bank: u8,
    pub pieces: &'static [Piece],
}

impl Layout {
    pub fn capacity(&self) -> usize {
        self.pieces.iter().map(|p| p.length).sum()
    }
}

const fn piece(flash: usize, length: usize, bank: u8, window: usize) -> Piece {
    Piece { flash, length, bank, window }
}

pub const LAYOUTS: &[Layout] = &[
    Layout {
        name: "modxo",
        size: 1024 * KB,
        boot: 0x040000,
        port: 0xDEAA,
        boot_bank: 0x01,
        // the last 4K hold the settings
        pieces: &[piece(0x080000, 256 * KB, 0x02, 0), piece(0x0C0000, 252 * KB, 0x03, 0)],
    },
    Layout {
        name: "aladdin1mb",
        size: 1024 * KB,
        boot: 0x0C0000,
        port: 0xF70F,
        boot_bank: 0x87,
        pieces: &[piece(0x000000, 508 * KB, 0x84, 0)],
    },
    Layout {
        name: "aladdin2mb",
        size: 2048 * KB,
        boot: 0x100000,
        port: 0xF70F,
        boot_bank: 0x14,
        // then the installer's logo (32K) and the settings (4K)
        pieces: &[
            piece(0x140000, 256 * KB, 0x15, 0),
            piece(0x180000, 256 * KB, 0x16, 0),
            piece(0x1C0000, 220 * KB, 0x17, 0),
        ],
    },
    Layout {
        name: "xenium",
        size: 2048 * KB,
        boot: 0x180000,
        port: 0x00EF,
        boot_bank: 1,
        pieces: &[piece(0x100000, 512 * KB, 2, 0), piece(0x1E0000, 96 * KB, 10, 0x20000)],
    },
    Layout {
        name: "xecuter",
        size: 2048 * KB,
        boot: 0x000000,
        port: 0xF502,
        boot_bank: 0x80,
        pieces: &[
            piece(0x040000, 256 * KB, 0x81, 0),
            piece(0x080000, 256 * KB, 0x82, 0),
            piece(0x0C0000, 128 * KB, 0x83, 0),
        ],
    },
    Layout {
        name: "xchanger",
        size: 1024 * KB,
        boot: 0x0C0000,
        port: 0x1912,
        boot_bank: 0,
        pieces: &[piece(0x000000, 508 * KB, 2, 0)],
    },
    Layout {
        name: "smartxx",
        size: 4096 * KB,
        boot: 0x1C0000,
        port: 0xF703,
        boot_bank: 0,
        pieces: &[piece(0x200000, 512 * KB, 0x0F, 0), piece(0x280000, 448 * KB, 0x10, 0)],
    },
    Layout {
        name: "smartxxopx",
        size: 2048 * KB,
        boot: 0x1C0000,
        port: 0xF703,
        boot_bank: 0,
        // the settings are in the first 64K of bank 3
        pieces: &[
            piece(0x110000, 192 * KB, 3, 0x10000),
            piece(0x140000, 256 * KB, 2, 0),
            piece(0x180000, 256 * KB, 1, 0),
        ],
    },
    // A 1 MB flash without a bank register, as xemu has: for trying builds out.
    Layout {
        name: "xemu",
        size: 1024 * KB,
        boot: 0x0C0000,
        port: 0,
        boot_bank: 0,
        pieces: &[piece(0x000000, 768 * KB, 0, 0)],
    },
];

pub fn find(name: &str) -> Option<&'static Layout> {
    LAYOUTS.iter().find(|l| l.name.eq_ignore_ascii_case(name))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn nothing_overlaps_or_leaves_the_flash() {
        for l in LAYOUTS {
            let mut used = vec![(l.boot, l.boot + BOOT_SIZE)];
            used.extend(l.pieces.iter().map(|p| (p.flash, p.flash + p.length)));
            used.sort();
            assert!(used.windows(2).all(|w| w[0].1 <= w[1].0), "{}", l.name);
            assert!(used.last().unwrap().1 <= l.size, "{}", l.name);
            assert!(l.pieces.len() <= 4 && l.pieces.iter().all(|p| p.length % 4 == 0));
        }
    }
}
