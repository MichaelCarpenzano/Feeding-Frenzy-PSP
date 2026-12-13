"""Compile Deluxe turn and idle cycles, including campaign hue variants."""

# Idle material is absent for J.D. and most non-player fish. The corresponding
# Windows fallback is the ordinary swim cycle.
IDLE_FRAMES = {"ANGEL": 6, "LION": 6, "ANGLER": 7, "ORCA": 7, "PUFFER": 7}
PLAYERS = {"ANGEL", "LION", "ANGLER", "JD", "ORCA"}


def fish_images(archive, images, styles, swims, sprite, scaled, hsv_sprite):
    """Add only the visible portion of each frame to the existing PSP atlas."""
    poses = {}
    for name, (folder, _) in swims.items():
        if name == "MERMAID":
            continue
        variants = [(0, None, 1.)]
        variants += [(skin, hsv, size) for (kind, hsv), (skin, size) in styles.items() if kind == name]
        for action, count in (("turn", 7 if name == "MINNOW" else 5), ("idle", IDLE_FRAMES.get(name, 0))):
            if not count:
                continue
            source = [sprite(archive, f"resources/{folder}/{action}/{action}_cycle.{i}.jpg")
                      for i in range(1, count + 1)]
            for skin, hsv, size in variants:
                frames = []
                bounds = []
                factors = []
                for i, frame in enumerate(source):
                    # Reserve the densest textures for the player. Other fish
                    # share the same poses during play and stage-end dispersal.
                    if not skin and name in PLAYERS and action == "idle":
                        density = .52
                    elif not skin and name in PLAYERS and i >= 3:
                        density = .48
                    else:
                        density = min(.6 * size, .44 if name == "MINNOW" else .32)
                    # The original turns run left to right. Only the idle
                    # cycle faces left throughout, like the swim frames.
                    if hsv:
                        frame = hsv_sprite(frame, hsv)
                    frame = scaled(frame, -density if action == "idle" else density, density)
                    # Values below 9 disappear in RGBA4444. Trim these before
                    # the atlas allocates its own linear-filtering border.
                    box = frame.getchannel("A").point(lambda a: 255 if a >= 9 else 0).getbbox()
                    if not box:
                        raise ValueError(f"Empty {name} {action} frame {i + 1}")
                    bounds.append(box)
                    frames.append(frame)
                    factors.append(.6 / density)
                if action == "idle":
                    # A common crop keeps the subtle fin and body motion of
                    # every idle loop registered to the same point.
                    x, y, r, b = zip(*bounds)
                    bounds = [(min(x), min(y), max(r), max(b))] * count
                sequence = poses.setdefault((name, skin), {})
                keys = []
                for i, (frame, box, factor) in enumerate(zip(frames, bounds, factors)):
                    key = (f"{action}_{name}_{skin}", i)
                    images[key] = frame.crop(box)
                    keys.append((key, factor))
                sequence[action] = keys
    return poses


def fish_tables(poses, frames, offsets):
    """Place native and recolored animations into a single indexed table."""
    lines = ["typedef struct { Frame art; float scale; } FishPose;",
             "typedef struct { unsigned short turn,turns,idle,idles; } FishActions;",
             "static const FishPose ART_FISH_POSES[] = {"]
    actions = []
    index = 0
    for (name, skin), seq in poses.items():
        slot = f"SPR_COUNT+{skin}" if skin else f"SPR_{name}"
        fields = []
        for action in ("turn", "idle"):
            keys = seq.get(action, ())
            fields += [str(index), str(len(keys))]
            for key, factor in keys:
                lines.append(f"    {{{frames[key]}, {factor:.8f}f}},")
                index += 1
        actions.append(f"    [{slot}] = {{{','.join(fields)}}},")
    return [*lines, "};", "static const FishActions ART_FISH_ACTIONS[] = {", *actions, "};"]
