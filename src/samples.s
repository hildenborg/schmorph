| the DMA samples (tools/mksmp.py); they have to be in ST RAM
        .text
        .globl  samples
        .balign 2
samples:
        .incbin "src/samples.bin"
        .balign 2
