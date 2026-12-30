        // zorn.dts dwc3@a600000, xHCI aperture only. SPI 133 + 32.
        Device (XHC0)
        {
            Name (_HID, "PNP0D10")
            Name (_UID, 0x20)
            Name (_CCA, Zero)
            Name (_CRS, ResourceTemplate ()
            {
                Memory32Fixed (ReadWrite, 0x0A600000, 0x0000C100)
                Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) { 0xA5 }
            })
        }
