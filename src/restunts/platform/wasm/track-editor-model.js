/* Chocolate Stunts editor document, CSTRK codec, and legacy TRK import. */
(function (root, factory) {
    const api = factory();
    if (typeof module === 'object' && module.exports) module.exports = api;
    else root.TrackEditorModel = api;
}(typeof globalThis !== 'undefined' ? globalThis : this, function () {
    'use strict';
    const SURFACES = ['Paved', 'Dirt', 'Ice'];
    const OVERPASS_PHYSICAL_MODEL = 22, OVERPASS_SURFACE_VERSION = 4;
    const SLALOM_PHYSICAL_MODEL = 34, TUNNEL_SLALOM_VERSION = 7;
    const TUNNEL_SLALOM_NAME = 'Tunnel with slalom';
    const TUNNEL_SLALOM_VERSION_ERROR = 'Tunnel with slalom requires Chocolate Stunts track version v7.';
    const ROLL_RAMP_PHYSICAL_MODEL = 35, ROLL_RAMP_VERSION = 8, ROLL_RAMP_DIRECTION_OFFSET = 2;
    const ROLL_RAMP_NAME = 'Barrel roll ramp';
    const ROLL_RAMP_VERSION_ERROR = 'Barrel roll ramp requires Chocolate Stunts track version v8.';
    const PINE_PHYSICAL_MODEL = 71, PINE_TREE_ID = 153, PINE_GROUP_VERSION = 9, PINE_SIX_VERSION = 10, PINE_COUNTS = [10, 6];
    const PINE_IMPORT_COUNT = 5, PINE_SIX_COUNT = 6, PINE_IMPORT_COUNTS = [...PINE_COUNTS, PINE_IMPORT_COUNT];
    const PINE_GROUP_VERSION_ERROR = 'Pine tree groups require Chocolate Stunts track version v9.';
    const PINE_SIX_VERSION_ERROR = 'Six-tree pine groups require Chocolate Stunts track version v10.';
    const WHEAT_FIELD_ID = 215, WHEAT_FIELD_PHYSICAL_MODEL = 75, WHEAT_FIELD_VERSION = 11;
    const TULIP_FIELD_ID = 216, TULIP_FIELD_PHYSICAL_MODEL = 76, TULIP_FIELD_VERSION = 12;
    const VINE_FIELD_ID = 217, VINE_FIELD_PHYSICAL_MODEL = 77, VINE_FIELD_VERSION = 12;
    const BLUE_CHECKPOINT_ID = 218, RED_CHECKPOINT_ID = 219, CHECKPOINT_VERSION = 13;
    const COMBINED_CHECKPOINT_ID = 220, COMBINED_CHECKPOINT_VERSION = 14;
    const SLALOM_BLUE_CHECKPOINT_ID = 221, SLALOM_RED_CHECKPOINT_ID = 222, SLALOM_COMBINED_CHECKPOINT_ID = 223;
    const SLALOM_CHECKPOINT_VERSION = 16;
    const BLUE_CHECKPOINT_PHYSICAL_MODEL = 78, RED_CHECKPOINT_PHYSICAL_MODEL = 79, COMBINED_CHECKPOINT_PHYSICAL_MODEL = 80;
    const CHECKPOINTS = new Map([
        [BLUE_CHECKPOINT_ID, { name: 'Blue checkpoint', physical: BLUE_CHECKPOINT_PHYSICAL_MODEL, version: CHECKPOINT_VERSION }],
        [RED_CHECKPOINT_ID, { name: 'Red checkpoint', physical: RED_CHECKPOINT_PHYSICAL_MODEL, version: CHECKPOINT_VERSION }],
        [COMBINED_CHECKPOINT_ID, { name: 'Blue / red checkpoint', physical: COMBINED_CHECKPOINT_PHYSICAL_MODEL, version: COMBINED_CHECKPOINT_VERSION }],
        [SLALOM_BLUE_CHECKPOINT_ID, { name: 'Slalom with blue checkpoint', physical: SLALOM_PHYSICAL_MODEL, version: SLALOM_CHECKPOINT_VERSION }],
        [SLALOM_RED_CHECKPOINT_ID, { name: 'Slalom with red checkpoint', physical: SLALOM_PHYSICAL_MODEL, version: SLALOM_CHECKPOINT_VERSION }],
        [SLALOM_COMBINED_CHECKPOINT_ID, { name: 'Slalom with blue / red checkpoint', physical: SLALOM_PHYSICAL_MODEL, version: SLALOM_CHECKPOINT_VERSION }]
    ]);
    function isCheckpoint(id) { return CHECKPOINTS.has(id); }
    function isSlalomCheckpoint(id) { return CHECKPOINTS.get(id)?.physical === SLALOM_PHYSICAL_MODEL; }
    const CROP_FIELDS = new Map([
        [WHEAT_FIELD_ID, { name: 'Wheat field', physical: WHEAT_FIELD_PHYSICAL_MODEL, version: WHEAT_FIELD_VERSION }],
        [TULIP_FIELD_ID, { name: 'Tulip field', physical: TULIP_FIELD_PHYSICAL_MODEL, version: TULIP_FIELD_VERSION }],
        [VINE_FIELD_ID, { name: 'Vine field', physical: VINE_FIELD_PHYSICAL_MODEL, version: VINE_FIELD_VERSION }]
    ]);
    function isCropField(id) { return CROP_FIELDS.has(id); }
    const OVERPASS_NAMES = ['Overpass over asphalt', 'Overpass over dirt', 'Overpass over ice'];
    const TERRAIN_SURFACES = ['Grass', 'Ice', 'Dirt', 'Water'];
    const PAINT_BRUSH_SIZES = Object.freeze([1, 2, 4, 8]);
    const LEVEL_BRUSH_SIZES = Object.freeze([1, 2, 4, 8]);
    const RAISE_LOWER_BRUSH_SIZES = Object.freeze([1, 2, 4, 8]);
    const PINE_BRUSH_SIZES = Object.freeze([1, 2, 4, 8]);
    const HORIZONS = ['Desert', 'Tropical', 'Alpine', 'City', 'Country'];
    const CUSTOM_HORIZON_VERSION = 15, CUSTOM_HORIZON_MAX_BYTES = 127, CUSTOM_HORIZON_LENGTH_BYTES = 2;
    const horizonEncoder = new TextEncoder(), horizonDecoder = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true });
    const VERSION = SLALOM_CHECKPOINT_VERSION, CSTRK_MIN_VERSION = 3, CSTRK_MAX_VERSION = 0xffff, CSTRK_HEADER_SIZE = 32;
    const WATER_TERRAIN_SURFACE = 3, DEFAULT_CORNER_SURFACE = WATER_TERRAIN_SURFACE;
    const CSTRK_CORNER_DIRECTION_MASK = 7, CSTRK_CORNER_SURFACE_SHIFT = 3, CSTRK_CORNER_ENCODING_MASK = 31;
    const CSTRK_HORIZON_OFFSET = 12, DEFAULT_HORIZON = 0;
    const MAGIC = [67, 83, 84, 82, 75, 26, 13, 10];
    const CORNER_PHYSICAL_MODELS = new Set([3, 21, 26]);
    const LARGE_BRANCH_LEFT_MODEL = 8, LARGE_BRANCH_RIGHT_MODEL = 9;
    const CORNER_MASKS = [9, 6, 9, 6], FORMER_CORNER_MASKS = [11, 14, 13, 7];
    const LARGE_BRANCH_RIGHT_MASKS = [7, 11, 14, 13];
    const groups = [{ id: 1, name: 'F1 · Roads' }, { id: 4, name: 'F4 · Stunts' }, { id: 5, name: 'F5 · Banked roads' },
        { id: 6, name: 'F6 · Large branches' }, { id: 7, name: 'F7 · Highway & chicanes' },
        { id: 8, name: 'F8 · Elevated roads' }, { id: 9, name: 'F9 · Corkscrews' }, { id: 10, name: 'F10 · Scenery' }];
    const TRK_MAX_ELEMENT = 181, TRK_CAR_MARKERS = new Set([2, 3]);
    // [original rotation, surface, multi-tile flag, physical model], from trkObjectList.
    const LEGACY = [[0,0,0,64],[0,0,0,0],[0,0,0,64],[0,0,0,64],[0,0,0,1],[256,0,0,1],[768,0,0,2],[0,0,0,2],[512,0,0,2],[256,0,0,2],[768,0,3,3],[0,0,3,3],[512,0,3,3],[256,0,3,3],[0,1,0,1],[256,1,0,1],[768,1,0,2],[0,1,0,2],[512,1,0,2],[256,1,0,2],[768,1,3,3],[0,1,3,3],[512,1,3,3],[256,1,3,3],[0,2,0,1],[256,2,0,1],[768,2,0,2],[0,2,0,2],[512,2,0,2],[256,2,0,2],[768,2,3,3],[0,2,3,3],[512,2,3,3],[256,2,3,3],[0,0,0,18],[768,0,0,18],[256,0,0,16],[768,0,0,16],[0,0,0,16],[512,0,0,16],[0,0,0,24],[256,0,0,24],[512,0,0,24],[768,0,0,24],[0,0,0,23],[256,0,0,23],[512,0,0,23],[768,0,0,23],[512,0,0,25],[0,0,0,25],[768,0,0,25],[256,0,0,25],[768,0,3,26],[0,0,3,26],[512,0,3,26],[256,0,3,26],[256,0,0,16],[768,0,0,16],[0,0,0,16],[512,0,0,16],[0,0,3,5],[256,0,3,4],[0,0,3,4],[256,0,3,5],[0,0,1,27],[256,0,2,27],[0,0,0,28],[768,0,0,28],[0,0,0,30],[256,0,0,30],[0,0,0,29],[512,0,0,29],[768,0,0,29],[256,0,0,29],[0,0,0,12],[0,0,0,6],[768,0,0,6],[512,0,0,6],[256,0,0,6],[0,0,0,7],[768,0,0,7],[512,0,0,7],[256,0,0,7],[0,0,0,31],[256,0,0,31],[0,0,1,35],[256,0,2,35],[0,0,3,8],[768,0,3,8],[512,0,3,8],[256,0,3,8],[0,0,3,9],[768,0,3,9],[512,0,3,9],[256,0,3,9],[256,0,0,17],[768,0,0,17],[0,0,0,17],[512,0,0,17],[0,0,0,20],[768,0,0,20],[0,0,0,22],[768,0,0,22],[0,0,0,19],[768,0,0,19],[768,0,3,21],[0,0,3,21],[512,0,3,21],[256,0,3,21],[0,0,0,11],[768,0,0,11],[0,-1,0,10],[256,-1,0,10],[512,-1,0,10],[768,-1,0,10],[0,0,0,34],[768,0,0,34],[0,0,3,32],[768,0,3,32],[512,0,3,32],[256,0,3,32],[0,0,3,33],[768,0,3,33],[512,0,3,33],[256,0,3,33],[0,1,0,12],[0,1,0,6],[768,1,0,6],[512,1,0,6],[256,1,0,6],[0,1,0,7],[768,1,0,7],[512,1,0,7],[256,1,0,7],[0,1,0,0],[512,1,0,0],[256,1,0,0],[768,1,0,0],[0,2,0,12],[0,2,0,6],[768,2,0,6],[512,2,0,6],[256,2,0,6],[0,2,0,7],[768,2,0,7],[512,2,0,7],[256,2,0,7],[0,2,0,0],[512,2,0,0],[256,2,0,0],[768,2,0,0],[0,0,0,74],[0,0,0,72],[0,0,0,71],[0,0,0,73],[0,0,0,66],[512,0,0,66],[768,0,0,66],[256,0,0,66],[0,0,0,65],[512,0,0,65],[768,0,0,65],[256,0,0,65],[0,0,0,68],[512,0,0,68],[768,0,0,68],[256,0,0,68],[0,-1,0,69],[512,-1,0,69],[768,-1,0,69],[256,-1,0,69],[0,0,0,70],[512,0,0,70],[768,0,0,70],[256,0,0,70],[0,-1,0,67],[512,-1,0,67],[768,-1,0,67],[256,-1,0,67],[512,0,0,0],[256,0,0,0],[768,0,0,0],[0,0,0,1],[768,0,0,1],[512,0,0,1],[256,0,0,1]];
    const physicalNames = { 0: 'Start / finish', 1: 'Road', 2: 'Sharp turn', 3: 'Big turn', 4: 'Chicane right-left',
        5: 'Chicane left-right', 6: 'Branch left', 7: 'Branch right', 8: 'Large branch left', 9: 'Large branch right',
        10: 'Highway transition', 11: 'Divided highway', 12: 'Crossroad', 16: 'Ramp', 17: 'Solid ramp',
        18: 'Elevated road', 19: 'Elevated span', 20: 'Solid elevated road', 21: 'Elevated turn', 22: 'Overpass',
        23: 'Bank entrance', 24: 'Bank exit', 25: 'Banked road', 26: 'Banked turn', 27: 'Loop', 28: 'Tunnel',
        29: 'Pipe entrance', 30: 'Pipe', 31: 'Half pipe', 32: 'Corkscrew up', 33: 'Corkscrew down',
        34: 'Slalom', 35: 'Horizontal corkscrew', 65: 'Barn', 66: 'Gas station', 67: 'Joe’s', 68: 'Office',
        69: 'Windmill', 70: 'Ship', 71: 'Pine tree', 72: 'Cactus', 73: 'Tennis court', 74: 'Palm tree', 64: 'Scenery' };
    function groupFor(id, physical) {
        if (id >= 151 && id <= 178) return 10;
        if (id >= 117 && id <= 124) return 9;
        if ([34, 35, 36, 37, 38, 39].includes(id) || (id >= 95 && id <= 108)) return 8;
        if ((id >= 60 && id <= 63) || (id >= 109 && id <= 114)) return 7;
        if (id >= 87 && id <= 94) return 6;
        if (id >= 40 && id <= 55) return 5;
        if ((id >= 56 && id <= 73) || id === 83 || id === 84 || id === 85 || id === 86 || id === 115 || id === 116) return 4;
        return 1;
    }
    const catalog = LEGACY.map((a, id) => {
        const width = (a[2] & 2) ? 2 : 1, height = (a[2] & 1) ? 2 : 1, physical = a[3];
        let mask = (1 << (width * height)) - 1;
        if (CORNER_PHYSICAL_MODELS.has(physical)) mask = CORNER_MASKS[a[0] / 256];
        if (physical === LARGE_BRANCH_LEFT_MODEL) mask = FORMER_CORNER_MASKS[a[0] / 256];
        if (physical === LARGE_BRANCH_RIGHT_MODEL) mask = LARGE_BRANCH_RIGHT_MASKS[a[0] / 256];
        if (id === 60 || id === 61) mask = 6;
        if (id === 62 || id === 63) mask = 9;
        const decoration = physical >= 64;
        return { id, name: physicalNames[physical] || 'Element ' + id, group: groupFor(id, physical), width, height, mask,
            rotation: a[0] / 256, physical, decoration, legacySurface: a[1],
            surfaces: [0, 1, 2] };
    }).filter(entry => entry.id > 0 && entry.id <= TRK_MAX_ELEMENT && !TRK_CAR_MARKERS.has(entry.id));
    for (const [id, field] of CROP_FIELDS) catalog.push({ id, name: field.name, group: 10, width: 1, height: 1, mask: 1,
        rotation: 0, physical: field.physical, decoration: true, legacySurface: 0, surfaces: [0, 1, 2] });
    for (const [id, checkpoint] of CHECKPOINTS) catalog.push({ id, name: checkpoint.name, group: isSlalomCheckpoint(id) ? 4 : 1,
        width: 1, height: 1, mask: 1, rotation: 0, physical: checkpoint.physical, decoration: false, legacySurface: 0, surfaces: [0, 1, 2] });
    const byId = new Map(catalog.map(a => [a.id, a]));
    // A family keeps distinct shapes and editor groups, while combining native rotations.
    function familyKey(entry) {
        return isSlalomCheckpoint(entry.id) ? 'checkpoint:' + entry.id : entry.group + ':' + entry.physical;
    }
    const libraryFamilies = new Map();
    for (const entry of catalog.filter(p => p.legacySurface <= 0)) {
        const key = familyKey(entry);
        if (!libraryFamilies.has(key)) libraryFamilies.set(key, []);
        libraryFamilies.get(key).push(entry);
    }
    const library = Array.from(libraryFamilies.values(), variants => variants.find(p => p.rotation === 0) || variants[0]).flatMap(piece =>
        piece.physical === OVERPASS_PHYSICAL_MODEL
            ? OVERPASS_NAMES.map((name, lowerSurface) => ({ ...piece, name, lowerSurface, key: 'overpass:' + lowerSurface }))
            : piece.physical === SLALOM_PHYSICAL_MODEL && !isSlalomCheckpoint(piece.id)
                ? [{ ...piece, key: 'piece:' + piece.id }, { ...piece, name: TUNNEL_SLALOM_NAME, tunnelSlalom: 1, key: 'tunnel-slalom' }]
                : piece.physical === ROLL_RAMP_PHYSICAL_MODEL
                    ? [{ ...piece, key: 'piece:' + piece.id }, { ...piece, name: ROLL_RAMP_NAME, rollRamp: 1, key: 'roll-ramp' }]
                : piece.physical === PINE_PHYSICAL_MODEL
                    ? [{ ...piece, key: 'piece:' + piece.id }, ...PINE_COUNTS.map(pineCount =>
                        ({ ...piece, name: 'Pine trees (' + pineCount + ')', pineCount, key: 'pine-trees:' + pineCount }))]
                : [{ ...piece, key: 'piece:' + piece.id }]);
    function withPaletteVariant(piece, selected) {
        if (selected.pineCount) return { ...piece, name: 'Pine trees (' + selected.pineCount + ')', pineCount: selected.pineCount, key: 'pine-trees:' + selected.pineCount };
        if (selected.rollRamp) return { ...piece, name: ROLL_RAMP_NAME, rollRamp: 1, key: 'roll-ramp' };
        if (selected.tunnelSlalom) return { ...piece, name: TUNNEL_SLALOM_NAME, tunnelSlalom: 1, key: 'tunnel-slalom' };
        return selected.physical === OVERPASS_PHYSICAL_MODEL && selected.lowerSurface !== undefined
            ? { ...piece, name: selected.name, lowerSurface: selected.lowerSurface, key: selected.key } : piece;
    }

    // These physical models admit travel in either direction in the game's route resolver.
    const HALF_TURN_SYMMETRIC_MODELS = new Set([1, 27, 28, 30, 31, 18, 19, 20, 22, 11, 34, 4, 5, 35]);
    // Ground-level directional artwork rotates without shifting projected height.
    const ROTATED_DIRECTIONAL_ARTWORK_MODELS = new Set([0, 2, 3, 6, 7, 8, 9, 10, 29, 23, 24, 25, 26]);
    const CROSSROAD_PHYSICAL_MODEL = 12, PIECE_DIRECTION_COUNT = 4, PIECE_AXIS_COUNT = 2;
    function integer(n, min, max, label) { if (!Number.isInteger(n) || n < min || n > max) throw new Error('Invalid ' + label + '.'); return n; }
    function asciiCaseFold(value) { return value.replace(/[A-Z]/g, character => character.toLowerCase()); }
    function validateCustomHorizonFilename(filename) {
        if (typeof filename !== 'string') throw new Error('Invalid custom horizon filename.');
        const encoded = horizonEncoder.encode(filename);
        if (encoded.length > CUSTOM_HORIZON_MAX_BYTES || horizonDecoder.decode(encoded) !== filename ||
            (filename && (filename.length <= 4 || !/\.png$/i.test(filename) || /[\x00-\x1f\x7f-\x9f<>:"/\\|?*]/.test(filename))))
            throw new Error('Custom horizon must be a PNG basename of at most ' + CUSTOM_HORIZON_MAX_BYTES + ' UTF-8 bytes.');
        return encoded;
    }
    function checkCustomHorizon(filename, version) {
        const encoded = validateCustomHorizonFilename(filename);
        if (encoded.length && version < CUSTOM_HORIZON_VERSION) throw new Error('Custom horizons require Chocolate Stunts track version v' + CUSTOM_HORIZON_VERSION + '.');
        return encoded;
    }
    function checkVersion(version) {
        if (Number.isInteger(version) && version > 0 && version < CSTRK_MIN_VERSION)
            throw new Error('Unsupported older Chocolate Stunts track version v' + version + '.');
        return integer(version, CSTRK_MIN_VERSION, CSTRK_MAX_VERSION, 'track version');
    }
    function pieceVariant(entry, direction) {
        integer(direction, 0, 3, 'piece direction');
        const variants = libraryFamilies.get(familyKey(entry));
        // Cardinal controls describe travel. The native roll ramp's yaw zero
        // travels south, opposite the editor's north-facing zero direction.
        const orientation = entry.rollRamp ? (direction + ROLL_RAMP_DIRECTION_OFFSET) % PIECE_DIRECTION_COUNT : direction;
        // Use original directional artwork when present. Symmetric pieces may have only
        // one or two native variants; explicit rotation supplies the remaining directions.
        const piece = variants.find(p => p.rotation === orientation) || variants.find(p => p.rotation === 0) || variants[0];
        return { piece: withPaletteVariant(piece, entry), rotation: (orientation - piece.rotation + PIECE_DIRECTION_COUNT) % PIECE_DIRECTION_COUNT };
    }
    function pieceDisplayVariant(entry, rotation = 0) {
        integer(rotation, 0, PIECE_DIRECTION_COUNT - 1, 'piece display rotation');
        const direction = (entry.rotation + rotation) % PIECE_DIRECTION_COUNT;
        const variants = libraryFamilies.get(familyKey(entry)) || [entry];
        const piece = withPaletteVariant(variants.find(candidate => candidate.rotation === 0) || variants[0], entry);
        // The launch lip is directional even though the backing corkscrew is symmetric.
        if (entry.rollRamp) return { piece, rotation: (direction - piece.rotation + PIECE_DIRECTION_COUNT) % PIECE_DIRECTION_COUNT };
        if (entry.physical === CROSSROAD_PHYSICAL_MODEL) {
            return { piece, rotation: 0 };
        }
        if (!HALF_TURN_SYMMETRIC_MODELS.has(entry.physical)) {
            if (ROTATED_DIRECTIONAL_ARTWORK_MODELS.has(entry.physical)) {
                return { piece, rotation: (direction - piece.rotation + PIECE_DIRECTION_COUNT) % PIECE_DIRECTION_COUNT };
            }
            // The native direction preserves the screen offset of elevated connectors;
            // rotating another direction's image would move those connectors.
            return pieceVariant(entry, direction);
        }
        const axis = direction % PIECE_AXIS_COUNT;
        // A single native image keeps every axis consistent; alternate native images
        // can have different outlines or even omit a connector at the tile boundary.
        return { piece, rotation: (axis - piece.rotation % PIECE_AXIS_COUNT + PIECE_AXIS_COUNT) % PIECE_AXIS_COUNT };
    }
    function checkTunnelSlalom(entry, tunnelSlalom, version) {
        integer(tunnelSlalom, 0, 1, 'tunnel with slalom flag');
        if (tunnelSlalom && entry.physical !== SLALOM_PHYSICAL_MODEL) throw new Error('Unsupported element flags: only slalom elements can include a tunnel.');
        if (tunnelSlalom && isSlalomCheckpoint(entry.id)) throw new Error('A slalom checkpoint cannot include a tunnel.');
        if (tunnelSlalom && version < TUNNEL_SLALOM_VERSION) throw new Error(TUNNEL_SLALOM_VERSION_ERROR);
    }
    function checkRollRamp(entry, rollRamp, version) {
        integer(rollRamp, 0, 1, 'barrel roll ramp flag');
        if (rollRamp && entry.physical !== ROLL_RAMP_PHYSICAL_MODEL) throw new Error('Unsupported element flags: only horizontal corkscrew elements can be barrel roll ramps.');
        if (rollRamp && version < ROLL_RAMP_VERSION) throw new Error(ROLL_RAMP_VERSION_ERROR);
    }
    function checkPineCount(entry, pineCount, version, importing = false) {
        if (pineCount !== 0 && !(importing ? PINE_IMPORT_COUNTS : PINE_COUNTS).includes(pineCount)) throw new Error('Unsupported element flags: invalid pine tree count.');
        if (pineCount && entry.physical !== PINE_PHYSICAL_MODEL) throw new Error('Unsupported element flags: only pine trees can form pine tree groups.');
        if (pineCount && version < PINE_GROUP_VERSION) throw new Error(PINE_GROUP_VERSION_ERROR);
        if (pineCount === PINE_SIX_COUNT && version < PINE_SIX_VERSION) throw new Error(PINE_SIX_VERSION_ERROR);
    }
    function checkCheckpoint(entry, version) {
        const checkpoint = CHECKPOINTS.get(entry.id);
        if (checkpoint && version < checkpoint.version) throw new Error(checkpoint.name + 's require Chocolate Stunts track version v' + checkpoint.version + '.');
    }
    function checkCropField(entry, version) {
        const field = CROP_FIELDS.get(entry.id);
        if (field && version < field.version) throw new Error(field.name + 's require Chocolate Stunts track version v' + field.version + '.');
    }
    function checkNotes(notes) {
        if (typeof notes !== 'string' || notes.length > 8000 || /[^\x09\x0a\x0d\x20-\x7e]/.test(notes))
            throw new Error('Notes must contain at most 8000 ASCII characters (text, tabs and line breaks).');
    }
    function rotatedFootprint(entry, rotation) {
        let { width, height, mask } = entry;
        for (let r = 0; r < rotation; r++) {
            let next = 0;
            for (let y = 0; y < height; y++) for (let x = 0; x < width; x++)
                if (mask & (1 << (y * width + x))) next |= 1 << (x * height + height - 1 - y);
            [width, height, mask] = [height, width, next];
        }
        return { width, height, mask };
    }
    function occupied(object) {
        const cells = [];
        for (let y = 0; y < object.height; y++) for (let x = 0; x < object.width; x++)
            if (object.mask & (1 << (y * object.width + x))) cells.push([object.x + x, object.y + y]);
        return cells;
    }
    const MIRROR_COUNTERPARTS = new Map([[4, 5], [5, 4], [6, 7], [7, 6], [8, 9], [9, 8],
        [23, 24], [24, 23], [32, 33], [33, 32]]);
    const MIRROR_CORNER_MODELS = new Set([2, 3, 21, 26]);
    const BANKED_ROAD_PHYSICAL_MODEL = 25;
    function quarterTurns(rotation) { return (rotation % PIECE_DIRECTION_COUNT + PIECE_DIRECTION_COUNT) % PIECE_DIRECTION_COUNT; }
    function selectionObjects(doc, rectangle) {
        if (!rectangle || typeof rectangle !== 'object') throw new Error('Select a rectangular track area first.');
        let { x, y, width, height } = rectangle;
        integer(width, 1, doc.width, 'selection width'); integer(height, 1, doc.height, 'selection height');
        integer(x, 0, doc.width - width, 'selection column'); integer(y, 0, doc.height - height, 'selection row');
        const selected = new Set();
        // Expanding a partial multi-tile selection can reach another element.
        // Continue until every piece intersecting the visible rectangle is whole.
        for (let changed = true; changed;) {
            changed = false;
            for (const object of doc.objects) {
                if (selected.has(object) || !occupied(object).some(([cx, cy]) => cx >= x && cy >= y && cx < x + width && cy < y + height)) continue;
                selected.add(object);
                const right = Math.max(x + width, object.x + object.width), bottom = Math.max(y + height, object.y + object.height);
                const left = Math.min(x, object.x), top = Math.min(y, object.y);
                if (left !== x || top !== y || right !== x + width || bottom !== y + height) changed = true;
                x = left; y = top; width = right - left; height = bottom - top;
            }
        }
        return { x, y, width, height, objects: doc.objects.filter(object => selected.has(object)) };
    }
    function freezeClipboard(width, height, objects) {
        return Object.freeze({ width, height, objects: Object.freeze(objects.map(object => Object.freeze({ ...object, ...(object.pineCount === PINE_IMPORT_COUNT ? { pineCount: PINE_SIX_COUNT } : {}) }))) });
    }
    function clipboardFromSelection(selection) {
        return freezeClipboard(selection.width, selection.height, selection.objects.map(object =>
            ({ ...object, x: object.x - selection.x, y: object.y - selection.y })));
    }
    function checkClipboard(clipboard) {
        if (!clipboard || typeof clipboard !== 'object') throw new Error('Copy or cut track elements before pasting.');
        integer(clipboard.width, 1, 90, 'clipboard width'); integer(clipboard.height, 1, 90, 'clipboard height');
        if (!Array.isArray(clipboard.objects) || !clipboard.objects.length || clipboard.objects.length > 8100)
            throw new Error('The clipboard contains no usable track elements.');
        for (const object of clipboard.objects) {
            const entry = object && byId.get(object.id);
            if (!entry) throw new Error('Unknown clipboard track element.');
            integer(object.rotation, 0, PIECE_DIRECTION_COUNT - 1, 'clipboard rotation');
            const footprint = rotatedFootprint(entry, object.rotation);
            if (object.width !== footprint.width || object.height !== footprint.height || object.mask !== footprint.mask)
                throw new Error('Clipboard footprint does not match its track element.');
            integer(object.x, 0, clipboard.width - object.width, 'clipboard column');
            integer(object.y, 0, clipboard.height - object.height, 'clipboard row');
            integer(object.surface, 0, SURFACES.length - 1, 'clipboard road surface');
            integer(object.lowerSurface ?? 0, 0, SURFACES.length - 1, 'clipboard lower road surface');
            integer(object.baseHeight, 0, TERRAIN_DISPLAY_MAX_HEIGHT, 'clipboard height');
            integer(object.slopeX, -1, 1, 'clipboard slope'); integer(object.slopeY, -1, 1, 'clipboard slope');
            checkCropField(entry, VERSION);
            checkCheckpoint(entry, VERSION);
            checkTunnelSlalom(entry, object.tunnelSlalom ?? 0, VERSION);
            checkRollRamp(entry, object.rollRamp ?? 0, VERSION);
            checkPineCount(entry, object.pineCount ?? 0, VERSION, true);
        }
    }
    function flipClipboard(clipboard, axis) {
        checkClipboard(clipboard);
        if (axis !== 'horizontal' && axis !== 'vertical') throw new Error('Choose a horizontal or vertical flip.');
        const horizontal = axis === 'horizontal';
        const objects = clipboard.objects.map(object => {
            const entry = byId.get(object.id), physical = MIRROR_COUNTERPARTS.get(entry.physical) ?? entry.physical;
            const counterpart = physical === entry.physical ? entry : catalog.find(candidate => candidate.physical === physical &&
                candidate.group === entry.group && candidate.legacySurface === entry.legacySurface && candidate.rotation === entry.rotation);
            if (!counterpart) throw new Error('This track element has no compatible flipped variant.');
            // Reflect the whole layout and each piece's direction together.
            // Native left/right partners preserve chicanes, branches, banking
            // and corkscrew geometry; one-handed stunts retain their own kind.
            const offset = MIRROR_CORNER_MODELS.has(entry.physical) ? 3 : entry.physical === BANKED_ROAD_PHYSICAL_MODEL ? 2 : 0;
            const rotation = quarterTurns(offset + (horizontal ? 0 : PIECE_AXIS_COUNT) - entry.rotation - object.rotation - counterpart.rotation);
            const footprint = rotatedFootprint(counterpart, rotation);
            let mask = 0;
            for (let y = 0; y < object.height; y++) for (let x = 0; x < object.width; x++)
                if (object.mask & (1 << (y * object.width + x))) mask |= 1 << ((horizontal ? y : object.height - 1 - y) * object.width + (horizontal ? object.width - 1 - x : x));
            if (footprint.width !== object.width || footprint.height !== object.height || footprint.mask !== mask)
                throw new Error('This track element cannot be flipped within its footprint.');
            const mirrored = { ...object, id: counterpart.id, rotation, ...footprint };
            if (horizontal) {
                mirrored.x = clipboard.width - object.x - object.width;
                mirrored.baseHeight += object.width * object.slopeX;
                mirrored.slopeX = object.slopeX ? -object.slopeX : 0;
            } else {
                mirrored.y = clipboard.height - object.y - object.height;
                mirrored.baseHeight += object.height * object.slopeY;
                mirrored.slopeY = object.slopeY ? -object.slopeY : 0;
            }
            return mirrored;
        });
        return freezeClipboard(clipboard.width, clipboard.height, objects);
    }
    function rotateClipboard(clipboard, amount) {
        checkClipboard(clipboard);
        if (!Number.isSafeInteger(amount)) throw new Error('Choose a whole number of quarter turns.');
        let rotated = freezeClipboard(clipboard.width, clipboard.height, clipboard.objects);
        for (let turn = 0, count = quarterTurns(amount); turn < count; turn++) {
            const objects = rotated.objects.map(object => {
                const rotation = quarterTurns(object.rotation + 1);
                const footprint = rotatedFootprint(byId.get(object.id), rotation);
                const expected = rotatedFootprint(object, 1);
                if (footprint.width !== expected.width || footprint.height !== expected.height || footprint.mask !== expected.mask)
                    throw new Error('This track element cannot be rotated within its footprint.');
                // Turn the whole rectangle clockwise, including each native
                // orientation and the support plane relative to its new origin.
                return { ...object, x: rotated.height - object.y - object.height, y: object.x,
                    rotation, ...footprint, baseHeight: object.baseHeight + object.height * object.slopeY,
                    slopeX: object.slopeY ? -object.slopeY : 0, slopeY: object.slopeX };
            });
            rotated = freezeClipboard(rotated.height, rotated.width, objects);
        }
        return rotated;
    }
    const TERRAIN_DISPLAY_CORNERS = [[0, 0], [1, 0], [1, 1], [0, 1]];
    const TERRAIN_DISPLAY_CORNER_COUNT = TERRAIN_DISPLAY_CORNERS.length;
    const TERRAIN_DISPLAY_MAX_HEIGHT = 4, TERRAIN_DISPLAY_HALF_LEVEL = .5;
    const CLASSIC_TERRAIN_BY_MASK = [0, 11, 14, 7, 13, -1, 10, 18, 12, 8, -1, 15, 9, 16, 17, 6];
    const CLASSIC_FLAT_GROUND = 0, CLASSIC_RAISED_GROUND = 6;
    const TRK_SIDE = 30, TRK_HORIZON_OFFSET = TRK_SIDE * TRK_SIDE;
    const TRK_TERRAIN_OFFSET = TRK_HORIZON_OFFSET + 1, TRK_SIZE = TRK_TERRAIN_OFFSET + TRK_SIDE * TRK_SIDE + 1;
    const TRK_BLISS_HEADER = [0x73, 0x6d, 0x64, 0x66, 0, 0, 0, 0]; // smdf followed by four zero bytes
    const TRK_LAKE = 1, TRK_FIRST_SHORE = 2, TRK_SHORE_CORNERS = [4, 3, 2, 1];
    const TRK_FIRST_CONTINUATION = 253, TRK_UNASSIGNED_HEIGHT = -1;
    const CLASSIC_FIRST_SLOPE = 7, CLASSIC_LAST_SLOPE = 10;
    const CLASSIC_HILL_ROADS = [[4, 39, 59, 98], [5, 36, 56, 95], [4, 38, 58, 97], [5, 37, 57, 96]];
    const CLASSIC_ROAD_PHYSICAL_MODEL = 1, CLASSIC_VERTICAL_ROAD = 4, CLASSIC_HORIZONTAL_ROAD = 5;
    // Revision 5 admitted these aligned models; revision 6 admits every model.
    const SLOPED_STUNT_PHYSICAL_MODELS = new Set([28, 34]);
    const SLOPED_STUNT_VERSION = 5;
    const GENERAL_SLOPE_VERSION = 6;
    const SLOPED_STUNT_VERSION_ERROR = 'Sloped tunnels and slaloms require Chocolate Stunts track version v5.';
    const GENERAL_SLOPE_VERSION_ERROR = 'This sloped element requires Chocolate Stunts track version v6.';
    const CLASSIC_PLACEMENT_ERROR = 'This element needs level ground or one continuous straight original hill slope beneath its occupied cells.';
    const EDITOR_LEVEL_GROUND_PHYSICAL_MODELS = new Set([10, 11]);
    const EDITOR_SLOPED_SCENERY_PHYSICAL_MODELS = new Set([71, 72, 74, ...Array.from(CROP_FIELDS.values(), field => field.physical)]);
    function requiredSlopeVersion(object, entry, profile) {
        if (!object.slopeX && !object.slopeY) return CSTRK_MIN_VERSION;
        if (object.width === 1 && object.height === 1) {
            const direction = (entry.rotation + object.rotation) % PIECE_DIRECTION_COUNT;
            if (SLOPED_STUNT_PHYSICAL_MODELS.has(entry.physical) &&
                direction % PIECE_AXIS_COUNT === (profile.terrain - CLASSIC_FIRST_SLOPE) % PIECE_AXIS_COUNT) return SLOPED_STUNT_VERSION;
            const native = entry.physical === CLASSIC_ROAD_PHYSICAL_MODEL
                ? (direction % PIECE_AXIS_COUNT ? CLASSIC_HORIZONTAL_ROAD : CLASSIC_VERTICAL_ROAD)
                : pieceVariant(entry, direction).piece.id;
            if (CLASSIC_HILL_ROADS[profile.terrain - CLASSIC_FIRST_SLOPE].includes(native)) return CSTRK_MIN_VERSION;
        }
        return GENERAL_SLOPE_VERSION;
    }
    function terrainProfile(heights) {
        if (!heights || heights.length !== TERRAIN_DISPLAY_CORNER_COUNT ||
            Array.from(heights).some(height => !Number.isInteger(height) || height < 0 || height > TERRAIN_DISPLAY_MAX_HEIGHT)) return null;
        const baseLevel = Math.min(...heights), topLevel = Math.max(...heights);
        if (baseLevel === topLevel) return { terrain: baseLevel ? CLASSIC_RAISED_GROUND : CLASSIC_FLAT_GROUND, baseLevel };
        if (topLevel - baseLevel !== 1) return null;
        const mask = Array.from(heights).reduce((bits, height, corner) => bits | ((height - baseLevel) << corner), 0);
        const terrain = CLASSIC_TERRAIN_BY_MASK[mask];
        return terrain < 0 ? null : { terrain, baseLevel };
    }
    function normalizeTerrain(vertices, width, height, direction) {
        const stride = width + 1, queue = Array.from({ length: vertices.length }, (_, index) => index);
        let cursor = 0;
        for (;;) {
            while (cursor < queue.length) {
                const index = queue[cursor++], x = index % stride, y = Math.floor(index / stride), level = vertices[index];
                for (let ny = Math.max(0, y - 1); ny <= Math.min(height, y + 1); ny++) {
                    for (let nx = Math.max(0, x - 1); nx <= Math.min(width, x + 1); nx++) {
                        const neighbor = ny * stride + nx, value = vertices[neighbor];
                        if (direction > 0 ? value < level - 1 : value > level + 1) {
                            vertices[neighbor] = level - direction; queue.push(neighbor);
                        }
                    }
                }
            }
            const adjustments = new Set();
            for (let y = 0; y < height; y++) for (let x = 0; x < width; x++) {
                const first = y * stride + x, indices = [first, first + 1, first + stride + 1, first + stride];
                const heights = indices.map(index => vertices[index]), low = Math.min(...heights), high = Math.max(...heights);
                if (high - low !== 1 || heights[0] !== heights[2] || heights[1] !== heights[3] || heights[0] === heights[1]) continue;
                // A saddle has no original hill tile. Merge the two diagonally touching
                // heights symmetrically, in the same monotone direction as the edit.
                for (const index of indices) if (vertices[index] === (direction > 0 ? low : high)) adjustments.add(index);
            }
            if (!adjustments.size) return;
            // Resolve every saddle from the same snapshot, so iteration order cannot
            // make rotated versions of the same edit choose different hill corners.
            for (const index of adjustments) { vertices[index] += direction; queue.push(index); }
        }
    }
    function terrainDisplayLayers(heights) {
        const profile = terrainProfile(heights);
        if (!profile) throw new Error('Invalid terrain display profile.');
        const h = Array.from(heights), baseLevel = profile.baseLevel;
        if (h.every(height => height === baseLevel)) return { baseLevel, layers: [] };
        const corners = TERRAIN_DISPLAY_CORNERS.map(point => point.slice());
        const next = corner => (corner + 1) % TERRAIN_DISPLAY_CORNER_COUNT;
        const previous = corner => (corner + TERRAIN_DISPLAY_CORNER_COUNT - 1) % TERRAIN_DISPLAY_CORNER_COUNT;
        const level = baseLevel + TERRAIN_DISPLAY_HALF_LEVEL;
        const high = h.map(height => height > level), raised = [];
        const crossings = corners.map((point, corner) => {
            const following = next(corner);
            if (high[corner] === high[following]) return null;
            return point.map((coordinate, axis) => (coordinate + corners[following][axis]) * TERRAIN_DISPLAY_HALF_LEVEL);
        });
        high.forEach((value, corner) => { if (value) raised.push(corner); });
        const polygons = [], contours = [];
        function cornerRegion(corner, isolatedHigh) {
            const before = crossings[previous(corner)], after = crossings[corner];
            // Turning through this interior point makes every corner a rotated L,
            // independent of the mesh's triangle diagonal or the painted materials.
            const horizontal = corners[corner][1] === corners[next(corner)][1];
            const elbow = horizontal ? [after[0], before[1]] : [before[0], after[1]];
            if (isolatedHigh) polygons.push([corners[corner], after, elbow, before]);
            else polygons.push([after, corners[next(corner)], corners[next(next(corner))], corners[previous(corner)], before, elbow]);
            contours.push([after, elbow, before]);
        }
        if (raised.length === 1) cornerRegion(raised[0], true);
        else if (raised.length === TERRAIN_DISPLAY_CORNER_COUNT - 1) cornerRegion(high.indexOf(false), false);
        else {
            const first = raised.find(corner => !high[previous(corner)]), last = next(first);
            polygons.push([crossings[previous(first)], corners[first], corners[last], crossings[last]]);
            contours.push([crossings[last], crossings[previous(first)]]);
        }
        return { baseLevel, layers: [{ level, polygons, contours }] };
    }
    class Document {
        constructor(width = 90, height = 90) {
            this.width = integer(width, 1, 90, 'track width'); this.height = integer(height, 1, 90, 'track height');
            this.vertices = new Uint8Array((width + 1) * (height + 1));
            this.cells = Array.from({ length: width * height }, () => ({ surface: 0, halfWaterCorner: 0 }));
            this.objects = []; this.notes = ''; this.horizon = DEFAULT_HORIZON; this.customHorizon = ''; this.version = VERSION; this.history = []; this.future = []; this.pending = null;
        }
        get canUndo() { return this.history.length > 0; }
        get canRedo() { return this.future.length > 0; }
        snapshot() { return { width: this.width, height: this.height, vertices: Array.from(this.vertices), cells: this.cells.map(a => ({ ...a })), objects: this.objects.map(a => ({ ...a })), notes: this.notes, horizon: this.horizon, customHorizon: this.customHorizon, version: this.version }; }
        restore(state) { this.width = state.width; this.height = state.height; this.vertices = Uint8Array.from(state.vertices); this.cells = state.cells.map(a => ({ ...a })); this.objects = state.objects.map(a => ({ ...a })); this.notes = state.notes; this.horizon = state.horizon; this.customHorizon = state.customHorizon ?? ''; this.version = state.version; }
        beginTransaction(label = 'Edit') { if (this.pending) throw new Error('An editor transaction is already active.'); this.pending = { label, before: this.snapshot() }; }
        endTransaction() {
            if (!this.pending) return false;
            const step = this.pending; this.pending = null; step.after = this.snapshot();
            if (JSON.stringify(step.before) === JSON.stringify(step.after)) return false;
            this.history.push(step); if (this.history.length > 100) this.history.shift(); this.future = []; return true;
        }
        cancelTransaction() { if (this.pending) { const before = this.pending.before; this.pending = null; this.restore(before); } }
        transaction(label, callback) {
            if (this.pending) return callback(this);
            this.beginTransaction(label);
            try { const result = callback(this); this.endTransaction(); return result; }
            catch (error) { this.cancelTransaction(); throw error; }
        }
        undo() { if (this.pending) this.endTransaction(); const step = this.history.pop(); if (!step) return false; this.restore(step.before); this.future.push(step); return true; }
        redo() { if (this.pending) this.endTransaction(); const step = this.future.pop(); if (!step) return false; this.restore(step.after); this.history.push(step); return true; }
        vertexIndex(x, y) { integer(x, 0, this.width, 'corner column'); integer(y, 0, this.height, 'corner row'); return y * (this.width + 1) + x; }
        cellIndex(x, y) { integer(x, 0, this.width - 1, 'tile column'); integer(y, 0, this.height - 1, 'tile row'); return y * this.width + x; }
        tileHeights(x, y) { this.cellIndex(x, y); const p = this.vertexIndex(x, y), stride = this.width + 1; return [this.vertices[p], this.vertices[p + 1], this.vertices[p + stride + 1], this.vertices[p + stride]]; }
        raise(x, y, delta = 1) {
            integer(delta, -1, 1, 'terrain change');
            return this.transaction(delta > 0 ? 'Raise terrain' : 'Lower terrain', () => {
                const p = this.vertexIndex(x, y), vertices = this.vertices.slice(), target = Math.max(0, Math.min(TERRAIN_DISPLAY_MAX_HEIGHT, this.vertices[p] + delta));
                if (target === this.vertices[p]) return target;
                vertices[p] = target; normalizeTerrain(vertices, this.width, this.height, delta);
                const invalid = this.objects.find(object => !this.supportsTerrain(object, vertices));
                if (invalid) throw new Error('Terrain would bend element ' + invalid.id + '. Remove or move it first.');
                this.vertices = vertices;
                return target;
            });
        }
        adjustArea(x, y, size, delta = 1, visitedCorners = null) {
            if (!RAISE_LOWER_BRUSH_SIZES.includes(size)) throw new Error('Invalid raise/lower brush size.');
            integer(delta, -1, 1, 'terrain change');
            this.cellIndex(x, y);
            if (visitedCorners !== null && !(visitedCorners instanceof Set)) throw new Error('Invalid terrain brush stroke.');
            if (delta === 0) return false;
            const right = Math.min(this.width, x + size), bottom = Math.min(this.height, y + size);
            return this.transaction(delta > 0 ? 'Raise terrain' : 'Lower terrain', () => {
                const vertices = this.vertices.slice(), selected = [], stride = this.width + 1;
                let changed = false;
                for (let row = y; row <= bottom; row++) for (let column = x; column <= right; column++) {
                    const index = row * stride + column;
                    if (visitedCorners?.has(index)) continue;
                    selected.push(index);
                    const target = Math.max(0, Math.min(TERRAIN_DISPLAY_MAX_HEIGHT, vertices[index] + delta));
                    changed ||= vertices[index] !== target;
                    vertices[index] = target;
                }
                if (changed) {
                    // Stage the complete patch before normalizing so overlapping
                    // corner edits cannot amplify one another within a stamp.
                    normalizeTerrain(vertices, this.width, this.height, delta);
                    const invalid = this.objects.find(object => !this.supportsTerrain(object, vertices));
                    if (invalid) throw new Error('Terrain would bend element ' + invalid.id + '. Remove or move it first.');
                    this.vertices = vertices;
                }
                if (visitedCorners) for (const index of selected) visitedCorners.add(index);
                return changed;
            });
        }
        paint(x, y, surface, halfWaterCorner = 0, cornerSurface = DEFAULT_CORNER_SURFACE) {
            integer(surface, 0, TERRAIN_SURFACES.length - 1, 'terrain surface');
            integer(halfWaterCorner, 0, 4, 'surface corner');
            integer(cornerSurface, 0, TERRAIN_SURFACES.length - 1, 'corner surface');
            if (halfWaterCorner && surface === cornerSurface) throw new Error('Choose different surfaces for a corner.');
            return this.transaction('Paint terrain', () => {
                const cell = { surface, halfWaterCorner };
                if (halfWaterCorner && cornerSurface !== DEFAULT_CORNER_SURFACE) cell.cornerSurface = cornerSurface;
                this.cells[this.cellIndex(x, y)] = cell;
            });
        }
        paintArea(x, y, size, surface) {
            if (!PAINT_BRUSH_SIZES.includes(size)) throw new Error('Invalid paint brush size.');
            integer(surface, 0, TERRAIN_SURFACES.length - 1, 'terrain surface');
            this.cellIndex(x, y);
            const right = Math.min(this.width, x + size), bottom = Math.min(this.height, y + size);
            return this.transaction('Paint terrain', () => {
                for (let row = y; row < bottom; row++) for (let column = x; column < right; column++)
                    this.paint(column, row, surface);
            });
        }
        paintLowerSurface(x, y, surface) {
            integer(surface, 0, TERRAIN_SURFACES.length - 1, 'terrain surface');
            const index = this.cellIndex(x, y), heights = this.tileHeights(x, y), profile = terrainProfile(heights);
            if (!profile) throw new Error('Invalid terrain profile.');
            const cell = this.cells[index], raised = heights.map((height, corner) => height > profile.baseLevel ? corner : -1).filter(corner => corner >= 0);
            let next = { surface, halfWaterCorner: 0 };
            if (raised.length) {
                // Only an outer hill corner has a flat low triangle. Its slope,
                // and every straight or inner hill profile, must retain its paint.
                if (raised.length !== 1) return false;
                const high = raised[0], low = (high + TERRAIN_DISPLAY_CORNER_COUNT / 2) % TERRAIN_DISPLAY_CORNER_COUNT;
                let hillSurface = cell.surface, lowSurface = cell.surface;
                if (cell.halfWaterCorner) {
                    const direction = cell.halfWaterCorner - 1, secondary = cell.cornerSurface ?? DEFAULT_CORNER_SURFACE;
                    if (direction === high) hillSurface = secondary;
                    else if (direction === low) lowSurface = secondary;
                    else throw new Error('This hill has a mixed surface. Lower surface cannot preserve both hill materials.');
                }
                if (lowSurface === surface) return false;
                if (hillSurface !== surface) {
                    next = { surface: hillSurface, halfWaterCorner: low + 1 };
                    if (surface !== DEFAULT_CORNER_SURFACE) next.cornerSurface = surface;
                }
            } else if (cell.surface === surface && !cell.halfWaterCorner) return false;
            return this.transaction('Paint lower surface', () => { this.cells[index] = next; return true; });
        }
        level(x, y, height, surface) { return this.levelArea(x, y, LEVEL_BRUSH_SIZES[0], height, surface); }
        levelArea(x, y, size, height, surface) {
            if (!LEVEL_BRUSH_SIZES.includes(size)) throw new Error('Invalid level brush size.');
            this.cellIndex(x, y);
            integer(height, 0, TERRAIN_DISPLAY_MAX_HEIGHT, 'terrain level');
            integer(surface, 0, TERRAIN_SURFACES.length - 1, 'terrain surface');
            const right = Math.min(this.width, x + size), bottom = Math.min(this.height, y + size);
            return this.transaction('Level terrain', () => {
                const vertices = this.vertices.slice(), affected = new Set(), stride = this.width + 1;
                let minimum = TERRAIN_DISPLAY_MAX_HEIGHT, maximum = 0;
                for (let vy = y; vy <= bottom; vy++) for (let vx = x; vx <= right; vx++) {
                    const value = this.vertices[vy * stride + vx];
                    minimum = Math.min(minimum, value); maximum = Math.max(maximum, value);
                }
                for (let row = y; row < bottom; row++) for (let column = x; column < right; column++)
                    affected.add(row * this.width + column);
                const clampEnvelope = direction => {
                    for (let vy = 0; vy <= this.height; vy++) for (let vx = 0; vx <= this.width; vx++) {
                        // Stage one continuous plateau and its legal slope envelope.
                        const distance = Math.max(x - vx, 0, vx - right, y - vy, vy - bottom);
                        const index = vy * stride + vx;
                        if (direction <= 0) vertices[index] = Math.min(height + distance, vertices[index]);
                        if (direction >= 0) vertices[index] = Math.max(height - distance, vertices[index]);
                    }
                };
                if (minimum < height && maximum > height) {
                    // A mixed-height footprint needs both directions. Lower first to a
                    // valid terrain whose target is at most height; the second pass
                    // only raises values below height, keeping every target corner fixed.
                    clampEnvelope(-1); normalizeTerrain(vertices, this.width, this.height, -1);
                    clampEnvelope(1); normalizeTerrain(vertices, this.width, this.height, 1);
                } else {
                    clampEnvelope(0);
                    normalizeTerrain(vertices, this.width, this.height, height >= maximum ? 1 : -1);
                }
                for (let vy = 0; vy <= this.height; vy++) for (let vx = 0; vx <= this.width; vx++) {
                    const index = vy * stride + vx;
                    if (vertices[index] === this.vertices[index]) continue;
                    for (let cy = Math.max(0, vy - 1); cy <= Math.min(this.height - 1, vy); cy++)
                        for (let cx = Math.max(0, vx - 1); cx <= Math.min(this.width - 1, vx); cx++) affected.add(cy * this.width + cx);
                }
                const invalid = this.objects.find(object => !this.supportsTerrain(object, vertices));
                if (invalid) throw new Error('Terrain would bend element ' + invalid.id + '. Remove or move it first.');
                const cells = this.cells.slice();
                for (const index of affected) cells[index] = { surface, halfWaterCorner: 0 };
                this.vertices = vertices; this.cells = cells;
            });
        }
        matchesPlane(object, vertices = this.vertices) {
            for (const [cx, cy] of occupied(object)) {
                for (let dy = 0; dy <= 1; dy++) for (let dx = 0; dx <= 1; dx++) {
                    const x = cx - object.x + dx, y = cy - object.y + dy;
                    if (vertices[(cy + dy) * (this.width + 1) + cx + dx] !== object.baseHeight + x * object.slopeX + y * object.slopeY) return false;
                }
            }
            return true;
        }
        supportsTerrain(object, vertices = this.vertices) {
            if (!this.matchesPlane(object, vertices)) return false;
            if (!object.slopeX && !object.slopeY) return true;
            const entry = byId.get(object.id);
            if (!entry || (object.slopeX && object.slopeY)) return false;
            const [cx, cy] = occupied(object)[0], first = cy * (this.width + 1) + cx, stride = this.width + 1;
            const profile = terrainProfile([vertices[first], vertices[first + 1], vertices[first + stride + 1], vertices[first + stride]]);
            if (!profile || profile.terrain < CLASSIC_FIRST_SLOPE || profile.terrain > CLASSIC_LAST_SLOPE) return false;
            const required = requiredSlopeVersion(object, entry, profile);
            return this.version >= required;
        }
        placement(id, x, y, surface = 0, rotation = 0, lowerSurface = 0, tunnelSlalom = 0, rollRamp = 0, pineCount = 0, allowExistingSlope = false) {
            const entry = byId.get(id); if (!entry) throw new Error('Unknown track element.');
            checkCropField(entry, this.version);
            checkCheckpoint(entry, this.version);
            checkTunnelSlalom(entry, tunnelSlalom, this.version);
            checkRollRamp(entry, rollRamp, this.version);
            if (pineCount === PINE_IMPORT_COUNT) pineCount = PINE_SIX_COUNT;
            checkPineCount(entry, pineCount, this.version);
            integer(surface, 0, 2, 'road surface'); integer(rotation, 0, 3, 'rotation'); integer(lowerSurface, 0, 2, 'lower road surface');
            if (entry.physical !== OVERPASS_PHYSICAL_MODEL && lowerSurface) throw new Error('Only overpasses have a lower road surface.');
            if (this.version < OVERPASS_SURFACE_VERSION && entry.physical === OVERPASS_PHYSICAL_MODEL && lowerSurface !== surface) throw new Error('Independent overpass road surfaces require Chocolate Stunts track version v4.');
            if (!entry.surfaces.includes(surface)) throw new Error(entry.name + ' does not support ' + SURFACES[surface].toLowerCase() + '.');
            const footprint = rotatedFootprint(entry, rotation);
            integer(x, 0, this.width - footprint.width, 'element column'); integer(y, 0, this.height - footprint.height, 'element row');
            const object = { id, x, y, rotation, surface: entry.decoration ? 0 : surface, lowerSurface, ...footprint };
            if (tunnelSlalom) object.tunnelSlalom = tunnelSlalom;
            if (rollRamp) object.rollRamp = rollRamp;
            if (pineCount) object.pineCount = pineCount;
            const [cx, cy] = occupied(object)[0], h = this.tileHeights(cx, cy), profile = terrainProfile(h);
            object.slopeX = h[1] - h[0]; object.slopeY = h[3] - h[0];
            object.baseHeight = h[0] - (cx - x) * object.slopeX - (cy - y) * object.slopeY;
            if (profile && profile.terrain >= CLASSIC_FIRST_SLOPE && profile.terrain <= CLASSIC_LAST_SLOPE) {
                const required = requiredSlopeVersion(object, entry, profile);
                if (this.version < required) throw new Error(required === SLOPED_STUNT_VERSION ? SLOPED_STUNT_VERSION_ERROR : GENERAL_SLOPE_VERSION_ERROR);
            }
            if (!this.supportsTerrain(object)) throw new Error(CLASSIC_PLACEMENT_ERROR);
            // Restrict new editor builds without changing file validation or removal.
            if (!allowExistingSlope && (object.slopeX || object.slopeY) && (EDITOR_LEVEL_GROUND_PHYSICAL_MODELS.has(entry.physical) ||
                (entry.decoration && !EDITOR_SLOPED_SCENERY_PHYSICAL_MODELS.has(entry.physical))))
                throw new Error(entry.name + ' can only be built on level ground in the editor.');
            const cells = new Set(occupied(object).map(([cx, cy]) => cy * this.width + cx));
            for (const existing of this.objects) if (occupied(existing).some(([cx, cy]) => cells.has(cy * this.width + cx)))
                throw new Error('This space is occupied. Remove the existing element first.');
            return object;
        }
        place(id, x, y, surface = 0, rotation = 0, lowerSurface = 0, tunnelSlalom = 0, rollRamp = 0, pineCount = 0) { return this.transaction('Place element', () => { const object = this.placement(id, x, y, surface, rotation, lowerSurface, tunnelSlalom, rollRamp, pineCount); this.objects.push(object); return object; }); }
        pineBrushPreview(x, y, size, pineCount, rotation = 0) {
            if (!PINE_BRUSH_SIZES.includes(size)) throw new Error('Invalid pine brush size.');
            if (!PINE_COUNTS.includes(pineCount)) throw new Error('Invalid pine tree count for the brush.');
            checkVersion(this.version);
            checkPineCount(byId.get(PINE_TREE_ID), pineCount, this.version);
            integer(rotation, 0, PIECE_DIRECTION_COUNT - 1, 'rotation');
            this.cellIndex(x, y);
            const right = Math.min(this.width, x + size), bottom = Math.min(this.height, y + size);
            const taken = new Set(this.objects.flatMap(object => occupied(object).map(([cx, cy]) => cy * this.width + cx)));
            // The brush visits separate single-tile groups. Inspect occupied cells once,
            // then reuse the regular placement checks without rescanning every element.
            const target = Object.create(this); target.objects = [];
            const result = [];
            for (let row = y; row < bottom; row++) for (let column = x; column < right; column++) {
                if (taken.has(row * this.width + column)) continue;
                const profile = terrainProfile(this.tileHeights(column, row));
                if (!profile) throw new Error('The pine brush encountered invalid terrain.');
                // Native plants support flat tiles and straight inclines; valid hill
                // corners stay untouched instead of making the whole brush fail.
                if (profile.terrain > CLASSIC_LAST_SLOPE) continue;
                result.push(target.placement(PINE_TREE_ID, column, row, 0, rotation, 0, 0, 0, pineCount));
            }
            return result;
        }
        placePineBrush(x, y, size, pineCount, rotation = 0) {
            const objects = this.pineBrushPreview(x, y, size, pineCount, rotation);
            return this.transaction('Place pine trees', () => {
                this.objects.push(...objects);
                return objects;
            });
        }
        erase(x, y) { return this.transaction('Remove element', () => { this.cellIndex(x, y); const index = this.objects.findIndex(object => occupied(object).some(([cx, cy]) => cx === x && cy === y)); if (index < 0) return false; this.objects.splice(index, 1); return true; }); }
        selection(rectangle) {
            const selected = selectionObjects(this, rectangle);
            return { ...selected, objects: selected.objects.map(object => ({ ...object })) };
        }
        copyRegion(rectangle) { return clipboardFromSelection(selectionObjects(this, rectangle)); }
        cutRegion(rectangle) {
            const selected = selectionObjects(this, rectangle), clipboard = clipboardFromSelection(selected);
            const removed = new Set(selected.objects);
            return this.transaction('Cut track elements', () => {
                this.objects = this.objects.filter(object => !removed.has(object));
                return clipboard;
            });
        }
        pastePreview(clipboard, x, y) {
            checkClipboard(clipboard);
            integer(x, 0, this.width - 1, 'paste column'); integer(y, 0, this.height - 1, 'paste row');
            if (x + clipboard.width > this.width || y + clipboard.height > this.height)
                throw new Error('The copied area extends beyond the track.');
            // Validate staged elements against the destination terrain without
            // editing the real document or scanning it once for every element.
            const target = Object.create(this); target.objects = [];
            const taken = new Set(this.objects.flatMap(object => occupied(object).map(([cx, cy]) => cy * this.width + cx)));
            const result = [];
            for (const source of clipboard.objects) {
                const object = target.placement(source.id, x + source.x, y + source.y, source.surface, source.rotation,
                    source.lowerSurface ?? 0, source.tunnelSlalom ?? 0, source.rollRamp ?? 0, source.pineCount ?? 0, true);
                // Imported scenery may retain an explicit road selection even
                // though new palette placement defaults it to paved.
                object.surface = source.surface;
                for (const [cx, cy] of occupied(object)) {
                    const cell = cy * this.width + cx;
                    if (taken.has(cell)) throw new Error('This space is occupied. Remove the existing element first.');
                    taken.add(cell);
                }
                result.push(object);
            }
            if (this.objects.length + result.length > 8100) throw new Error('Too many track elements.');
            return result;
        }
        pasteRegion(clipboard, x, y) {
            const objects = this.pastePreview(clipboard, x, y);
            return this.transaction('Paste track elements', () => {
                this.objects.push(...objects);
                return objects;
            });
        }
        setNotes(notes) { checkNotes(notes); return this.transaction('Edit notes', () => { this.notes = notes; }); }
        setHorizon(horizon, customHorizon = '') {
            integer(horizon, DEFAULT_HORIZON, HORIZONS.length - 1, 'horizon'); checkCustomHorizon(customHorizon, this.version);
            return this.transaction('Change horizon', () => { this.horizon = horizon; this.customHorizon = customHorizon; });
        }
        setCustomHorizon(filename) { return this.setHorizon(this.horizon, filename); }
        validate(importing = false) {
            const errors = [], occupiedCells = new Set();
            try { integer(this.width, 1, 90, 'track width'); integer(this.height, 1, 90, 'track height'); checkNotes(this.notes); integer(this.horizon, DEFAULT_HORIZON, HORIZONS.length - 1, 'horizon'); checkVersion(this.version); checkCustomHorizon(this.customHorizon, this.version); } catch (error) { errors.push(error.message); }
            if (this.vertices.length !== (this.width + 1) * (this.height + 1) || this.cells.length !== this.width * this.height) errors.push('Track dimensions do not match its terrain.');
            for (let y = 0; y <= this.height; y++) for (let x = 0; x <= this.width; x++) {
                const level = this.vertices[y * (this.width + 1) + x];
                if (level > 4) errors.push('Terrain exceeds four levels.');
                if (x < this.width && Math.abs(level - this.vertices[y * (this.width + 1) + x + 1]) > 1) errors.push('Terrain rises more than one level per edge.');
                if (y < this.height && Math.abs(level - this.vertices[(y + 1) * (this.width + 1) + x]) > 1) errors.push('Terrain rises more than one level per edge.');
            }
            for (let y = 0; y < this.height; y++) for (let x = 0; x < this.width; x++)
                if (!terrainProfile(this.tileHeights(x, y))) errors.push('Terrain must use original flat, slope, or hill-corner profiles.');
            for (const cell of this.cells) {
                const cornerSurface = !cell.halfWaterCorner || cell.cornerSurface === undefined ? DEFAULT_CORNER_SURFACE : cell.cornerSurface;
                if (!Number.isInteger(cell.surface) || cell.surface < 0 || cell.surface >= TERRAIN_SURFACES.length ||
                    !Number.isInteger(cell.halfWaterCorner) || cell.halfWaterCorner < 0 || cell.halfWaterCorner > 4 ||
                    !Number.isInteger(cornerSurface) || cornerSurface < 0 || cornerSurface >= TERRAIN_SURFACES.length ||
                    (cell.halfWaterCorner && cornerSurface === cell.surface)) errors.push('Invalid terrain surface.');
            }
            if (this.objects.length > 8100) errors.push('Too many track elements.');
            for (const object of this.objects) {
                try {
                    integer(object.id, 1, SLALOM_COMBINED_CHECKPOINT_ID, 'element ID'); integer(object.x, 0, this.width - object.width, 'element column'); integer(object.y, 0, this.height - object.height, 'element row');
                    integer(object.width, 1, 2, 'element width'); integer(object.height, 1, 2, 'element height');
                    integer(object.mask, 1, (1 << (object.width * object.height)) - 1, 'element footprint');
                    integer(object.rotation, 0, 3, 'element rotation'); integer(object.surface, 0, 2, 'element surface');
                    integer(object.baseHeight, 0, 4, 'element height'); integer(object.slopeX, -1, 1, 'element slope'); integer(object.slopeY, -1, 1, 'element slope');
                    const entry = byId.get(object.id);
                    if (!entry) throw new Error('Unknown track element.');
                    checkCropField(entry, this.version);
                    checkCheckpoint(entry, this.version);
                    checkTunnelSlalom(entry, object.tunnelSlalom ?? 0, this.version);
                    checkRollRamp(entry, object.rollRamp ?? 0, this.version);
                    checkPineCount(entry, object.pineCount ?? 0, this.version, importing);
                    const lowerSurface = object.lowerSurface ?? 0;
                    integer(lowerSurface, 0, 2, 'lower road surface');
                    if (entry.physical !== OVERPASS_PHYSICAL_MODEL && lowerSurface) throw new Error('Only overpasses have a lower road surface.');
                    if (this.version < OVERPASS_SURFACE_VERSION && entry.physical === OVERPASS_PHYSICAL_MODEL && lowerSurface !== object.surface) throw new Error('Independent overpass road surfaces require Chocolate Stunts track version v4.');
                    const footprint = rotatedFootprint(entry, object.rotation);
                    if (object.width !== footprint.width || object.height !== footprint.height || object.mask !== footprint.mask) throw new Error('Element footprint does not match its catalog geometry.');
                    if (!entry.surfaces.includes(object.surface)) throw new Error('Element does not support the selected road surface.');
                    if (object.slopeX || object.slopeY) {
                        const [cx, cy] = occupied(object)[0], profile = terrainProfile(this.tileHeights(cx, cy));
                        if (profile && profile.terrain >= CLASSIC_FIRST_SLOPE && profile.terrain <= CLASSIC_LAST_SLOPE) {
                            const required = requiredSlopeVersion(object, entry, profile);
                            if (this.version < required) throw new Error(required === SLOPED_STUNT_VERSION ? SLOPED_STUNT_VERSION_ERROR : GENERAL_SLOPE_VERSION_ERROR);
                        }
                    }
                    if (!this.supportsTerrain(object)) throw new Error(CLASSIC_PLACEMENT_ERROR);
                    for (const [x, y] of occupied(object)) { const key = y * this.width + x; if (occupiedCells.has(key)) throw new Error('Track elements overlap.'); occupiedCells.add(key); }
                } catch (error) { errors.push(error.message); }
            }
            return [...new Set(errors)];
        }
    }
    function decodeTrk(input) {
        const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
        // Bliss can append editor metadata after the standard map and its padding byte.
        if (bytes.length !== TRK_SIZE && !TRK_BLISS_HEADER.every((byte, i) => bytes[TRK_SIZE + i] === byte))
            throw new Error(`Invalid legacy .trk length. Expected ${TRK_SIZE} bytes or a map with a Bliss metadata trailer.`);

        const doc = new Document(TRK_SIDE, TRK_SIDE);
        doc.horizon = integer(bytes[TRK_HORIZON_OFFSET], DEFAULT_HORIZON, HORIZONS.length - 1, 'legacy horizon');
        const heights = new Int8Array(doc.vertices.length).fill(TRK_UNASSIGNED_HEIGHT);
        // Legacy terrain stores a shape per tile. CSTRK stores shared heights at its corners.
        for (let y = 0; y < TRK_SIDE; y++) for (let x = 0; x < TRK_SIDE; x++) {
            const index = doc.cellIndex(x, y), terrain = bytes[TRK_TERRAIN_OFFSET + index];
            const mask = terrain < CLASSIC_RAISED_GROUND ? 0 : CLASSIC_TERRAIN_BY_MASK.indexOf(terrain);
            if (mask < 0) throw new Error(`Unknown legacy terrain ${terrain} at column ${x + 1}, row ${y + 1}.`);
            for (const [corner, [dx, dy]] of TERRAIN_DISPLAY_CORNERS.entries()) {
                const vertex = doc.vertexIndex(x + dx, y + dy), height = (mask >> corner) & 1;
                if (heights[vertex] !== TRK_UNASSIGNED_HEIGHT && heights[vertex] !== height)
                    throw new Error(`Legacy terrain heights do not match at column ${x + 1}, row ${y + 1}.`);
                heights[vertex] = height;
            }
            if (terrain === TRK_LAKE) doc.cells[index].surface = WATER_TERRAIN_SURFACE;
            else doc.cells[index].halfWaterCorner = TRK_SHORE_CORNERS[terrain - TRK_FIRST_SHORE] ?? 0;
        }
        doc.vertices.set(heights);

        // Element rows run south to north. Continuations and car decorations have no CSTRK object.
        for (let y = 0; y < TRK_SIDE; y++) for (let x = 0; x < TRK_SIDE; x++) {
            const id = bytes[(TRK_SIDE - 1 - y) * TRK_SIDE + x];
            if (!id || id >= TRK_FIRST_CONTINUATION || TRK_CAR_MARKERS.has(id)) continue;
            const entry = id <= TRK_MAX_ELEMENT ? byId.get(id) : undefined;
            const location = `column ${x + 1}, row ${y + 1}`;
            if (!entry) throw new Error(`Unknown legacy track element ${id} at ${location}.`);
            const surface = Math.max(0, entry.legacySurface);
            const lowerSurface = entry.physical === OVERPASS_PHYSICAL_MODEL ? surface : 0;
            try {
                doc.objects.push(doc.placement(id, x, y, surface, 0, lowerSurface, 0, 0, 0, true));
            } catch (error) {
                throw new Error(`Could not import legacy track element ${id} at ${location}. ${error.message}`);
            }
        }
        const errors = doc.validate(); if (errors.length) throw new Error(errors.join(' '));
        return doc;
    }
    function encodeCstrk(doc) {
        const errors = doc.validate(); if (errors.length) throw new Error(errors.join(' '));
        const customHorizon = validateCustomHorizonFilename(doc.customHorizon);
        const payload = doc.vertices.length + doc.cells.length * 2 + doc.objects.length * 16 + doc.notes.length +
            (customHorizon.length ? CUSTOM_HORIZON_LENGTH_BYTES + customHorizon.length : 0);
        const a = new Uint8Array(CSTRK_HEADER_SIZE + payload), v = new DataView(a.buffer); a.set(MAGIC);
        v.setUint16(8, doc.version, true); v.setUint16(10, CSTRK_HEADER_SIZE, true);
        v.setUint32(CSTRK_HORIZON_OFFSET, doc.horizon, true); v.setUint16(16, doc.width, true); v.setUint16(18, doc.height, true);
        v.setUint32(20, doc.notes.length, true); v.setUint32(24, doc.objects.length, true); v.setUint32(28, payload, true);
        let p = CSTRK_HEADER_SIZE; a.set(doc.vertices, p); p += doc.vertices.length;
        for (const cell of doc.cells) {
            const cornerSurface = cell.cornerSurface === undefined ? DEFAULT_CORNER_SURFACE : cell.cornerSurface;
            a[p++] = cell.surface;
            a[p++] = cell.halfWaterCorner ? cell.halfWaterCorner | ((cornerSurface ^ DEFAULT_CORNER_SURFACE) << CSTRK_CORNER_SURFACE_SHIFT) : 0;
        }
        for (const o of doc.objects) {
            v.setUint16(p, o.id, true); a.set([o.x, o.y, o.rotation, o.surface, o.width, o.height, o.mask, o.baseHeight], p + 2);
            v.setInt8(p + 10, o.slopeX); v.setInt8(p + 11, o.slopeY); a[p + 12] = doc.version < OVERPASS_SURFACE_VERSION ? 0 : o.lowerSurface ?? 0;
            a[p + 13] = o.tunnelSlalom ?? 0; a[p + 14] = o.rollRamp ?? 0; a[p + 15] = o.pineCount ?? 0; p += 16;
        }
        for (let i = 0; i < doc.notes.length; i++) a[p++] = doc.notes.charCodeAt(i);
        if (customHorizon.length) { v.setUint16(p, customHorizon.length, true); a.set(customHorizon, p + CUSTOM_HORIZON_LENGTH_BYTES); }
        return a;
    }
    function decodeCstrk(input) {
        const a = input instanceof Uint8Array ? input : new Uint8Array(input);
        if (a.length < CSTRK_HEADER_SIZE || !MAGIC.every((n, i) => a[i] === n)) throw new Error('This is not a Chocolate Stunts track.');
        const v = new DataView(a.buffer, a.byteOffset, a.byteLength);
        const version = v.getUint16(8, true), horizon = v.getUint32(CSTRK_HORIZON_OFFSET, true);
        checkVersion(version);
        if (v.getUint16(10, true) !== CSTRK_HEADER_SIZE) throw new Error('Unsupported Chocolate Stunts track header size.');
        integer(horizon, DEFAULT_HORIZON, HORIZONS.length - 1, 'horizon');
        const width = v.getUint16(16, true), height = v.getUint16(18, true), notesLength = v.getUint32(20, true), count = v.getUint32(24, true), payload = v.getUint32(28, true);
        const doc = new Document(width, height), expected = doc.vertices.length + doc.cells.length * 2 + count * 16 + notesLength;
        if (notesLength > 8000 || count > 8100 || payload < expected || a.length !== CSTRK_HEADER_SIZE + payload) throw new Error('Invalid or truncated Chocolate Stunts track.');
        if (payload > expected && version < CUSTOM_HORIZON_VERSION) throw new Error('Custom horizons require Chocolate Stunts track version v' + CUSTOM_HORIZON_VERSION + '.');
        doc.horizon = horizon; doc.version = version;
        let p = CSTRK_HEADER_SIZE; doc.vertices.set(a.subarray(p, p + doc.vertices.length)); p += doc.vertices.length;
        for (const cell of doc.cells) {
            cell.surface = a[p++];
            const encoded = a[p++], direction = encoded & CSTRK_CORNER_DIRECTION_MASK;
            if ((encoded & ~CSTRK_CORNER_ENCODING_MASK) || (!direction && encoded)) throw new Error('Invalid terrain corner encoding.');
            cell.halfWaterCorner = direction;
            const cornerSurface = (encoded >> CSTRK_CORNER_SURFACE_SHIFT) ^ DEFAULT_CORNER_SURFACE;
            if (direction && cornerSurface !== DEFAULT_CORNER_SURFACE) cell.cornerSurface = cornerSurface;
        }
        for (let i = 0; i < count; i++, p += 16) {
            if ((version < OVERPASS_SURFACE_VERSION && a[p + 12]) ||
                (version < TUNNEL_SLALOM_VERSION && a[p + 13]) || a[p + 13] > 1 ||
                (version < ROLL_RAMP_VERSION && a[p + 14]) || a[p + 14] > 1 ||
                (version < PINE_GROUP_VERSION && a[p + 15]) || (version < PINE_SIX_VERSION && a[p + 15] === PINE_SIX_COUNT) ||
                (a[p + 15] !== 0 && !PINE_IMPORT_COUNTS.includes(a[p + 15]))) throw new Error('Unsupported element flags.');
            const id = v.getUint16(p, true), surface = a[p + 5];
            const lowerSurface = version < OVERPASS_SURFACE_VERSION && byId.get(id)?.physical === OVERPASS_PHYSICAL_MODEL ? surface : a[p + 12];
            const object = { id, x: a[p + 2], y: a[p + 3], rotation: a[p + 4], surface, lowerSurface, width: a[p + 6], height: a[p + 7], mask: a[p + 8], baseHeight: a[p + 9], slopeX: v.getInt8(p + 10), slopeY: v.getInt8(p + 11) };
            if (a[p + 13]) object.tunnelSlalom = a[p + 13];
            if (a[p + 14]) object.rollRamp = a[p + 14];
            if (a[p + 15]) object.pineCount = a[p + 15];
            const entry = byId.get(id);
            if (entry && (CORNER_PHYSICAL_MODELS.has(entry.physical) ||
                entry.physical === LARGE_BRANCH_LEFT_MODEL || entry.physical === LARGE_BRANCH_RIGHT_MODEL)) {
                const formerMask = CORNER_PHYSICAL_MODELS.has(entry.physical)
                    ? FORMER_CORNER_MASKS[entry.rotation] : (1 << (entry.width * entry.height)) - 1;
                const former = rotatedFootprint({ ...entry, mask: formerMask }, object.rotation);
                if (object.width === former.width && object.height === former.height && object.mask === former.mask) {
                    if (!doc.supportsTerrain(object)) throw new Error(CLASSIC_PLACEMENT_ERROR);
                    object.mask = rotatedFootprint(entry, object.rotation).mask;
                }
            }
            doc.objects.push(object);
        }
        doc.notes = String.fromCharCode(...a.subarray(p, p + notesLength)); p += notesLength;
        if (p < a.length) {
            if (p + CUSTOM_HORIZON_LENGTH_BYTES > a.length) throw new Error('Truncated custom horizon filename.');
            const length = v.getUint16(p, true); p += CUSTOM_HORIZON_LENGTH_BYTES;
            if (!length || length > CUSTOM_HORIZON_MAX_BYTES || p + length !== a.length) throw new Error('Invalid custom horizon filename length.');
            try { doc.customHorizon = horizonDecoder.decode(a.subarray(p)); }
            catch (_) { throw new Error('Invalid UTF-8 custom horizon filename.'); }
        }
        // Validate every field against the original wire revision before upgrading.
        const errors = doc.validate(true); if (errors.length) throw new Error(errors.join(' '));
        for (const object of doc.objects) if (object.pineCount === PINE_IMPORT_COUNT) object.pineCount = PINE_SIX_COUNT;
        doc.version = Math.max(version, VERSION);
        return doc;
    }
    return { Document, catalog, library, pieceVariant, pieceDisplayVariant, terrainProfile, terrainDisplayLayers, groups, SURFACES, TERRAIN_SURFACES, PAINT_BRUSH_SIZES, LEVEL_BRUSH_SIZES, RAISE_LOWER_BRUSH_SIZES, PINE_BRUSH_SIZES, HORIZONS, VERSION, CUSTOM_HORIZON_VERSION, CUSTOM_HORIZON_MAX_BYTES, validateCustomHorizonFilename, asciiCaseFold, WHEAT_FIELD_ID, WHEAT_FIELD_VERSION, TULIP_FIELD_ID, TULIP_FIELD_VERSION, VINE_FIELD_ID, VINE_FIELD_VERSION, isCropField, BLUE_CHECKPOINT_ID, RED_CHECKPOINT_ID, CHECKPOINT_VERSION, COMBINED_CHECKPOINT_ID, COMBINED_CHECKPOINT_VERSION, BLUE_CHECKPOINT_PHYSICAL_MODEL, RED_CHECKPOINT_PHYSICAL_MODEL, COMBINED_CHECKPOINT_PHYSICAL_MODEL, SLALOM_BLUE_CHECKPOINT_ID, SLALOM_RED_CHECKPOINT_ID, SLALOM_COMBINED_CHECKPOINT_ID, SLALOM_CHECKPOINT_VERSION, isCheckpoint, isSlalomCheckpoint, OVERPASS_PHYSICAL_MODEL, SLALOM_PHYSICAL_MODEL, TUNNEL_SLALOM_VERSION, ROLL_RAMP_PHYSICAL_MODEL, ROLL_RAMP_VERSION, PINE_PHYSICAL_MODEL, PINE_GROUP_VERSION, PINE_SIX_VERSION, DEFAULT_CORNER_SURFACE, encodeCstrk, decodeCstrk, decodeTrk, occupied, rotatedFootprint, flipClipboard, rotateClipboard };
}));
