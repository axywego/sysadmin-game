# SysAdmin Lab — original 3D assets

All models, texture pixels and studio shaders in this directory were created for this game. There are no downloaded manufacturer models, logos, commercial game assets or textures. The submitted model and texture artwork is offered under CC0-1.0; this statement covers only the newly supplied artwork, not the existing game, raylib, fonts or any third-party code.

## Format and authoring

Wavefront OBJ, one mesh per file, Y up. Face corners contain position, normal and UV. The shared atlas is materials.png. Most device fronts point to local -Z; service-bench variants are supplied in their horizontal repair pose. The runtime fits each model to its simulation footprint and applies the same atlas / shader whether standing, carried, dropped or on a bench. In a separate modeling tool, assign materials.png as the UV-mapped base-color texture. No MTL is loaded for each object; the GPU atlas is shared.

The hand-authored procedural designs in tools/generate_pc_models.py, tools/generate_office_models.py and tools/generate_room_models.py are the editable sources. tools/meshkit.py handles bevels, rods, fan geometry primitives, OBJ UVs and the material tiles. Rebuild from the repository root with:

    python tools/generate_room_models.py
    python tools/generate_office_models.py
    python tools/generate_pc_models.py

Python and Pillow are needed only to regenerate artwork. No internet, Python, image generator, Blender or downloaded model pack is required to play. Keep the entire assets folder next to the executable.

## Scope

Separate assets exist for closed/open PC enclosures, bench shell and panel, motherboard, processor, cooler, memory, SSD, PSU, NIC, connectors, display, input devices, network equipment, rack, furniture, delivery packaging and selected office props. Wires remain dynamic because their endpoints change during play. Structural walls, interaction highlights and screen status graphics are deliberately not static models.
