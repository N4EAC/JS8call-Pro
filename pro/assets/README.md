# JS8call Pro application icon

`js8call-pro.svg` retains the original monogram paths from `artwork/icon_1024.svg`. The artwork is scaled within a round white face and gains a visible blue **Pro** badge. The circle's exterior is transparent. The original upstream SVG and PNG are unchanged.

PNG, macOS ICNS and Windows ICO variants are rendered from this vector source. The GUI uses the PNG as its window icon; macOS and Windows bundles use their platform icon formats. Linux desktop metadata refers to the installed PNG.

The optional `tools/icon-renderer` utility renders this SVG with Qt5 Gui/Svg for asset development only. It is not linked into the app. The app's message-codec dependency is Qt6 Core, unrelated to this resource tool. Preserve the upstream artwork's applicable notices when distributing these derivatives.
