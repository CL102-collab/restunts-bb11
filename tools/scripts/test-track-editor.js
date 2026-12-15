#!/usr/bin/env node
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const model = require('../../src/restunts/platform/wasm/track-editor-model.js');
const resources = require('../../src/restunts/platform/wasm/track-editor-resources.js');

function test(name, callback) { callback(); console.log('PASS ' + name); }
test('library combines rotated alternatives while preserving distinct shapes and groups', () => {
    assert.deepEqual(model.groups.map(g => model.library.filter(p => p.group === g.id).length), [10, 13, 4, 2, 4, 9, 2, 15]);
    const family = p => model.isSlalomCheckpoint(p.id) ? p.id : p.group + ':' + p.physical;
    const families = new Set(model.library.map(family));
    assert.equal(families.size + model.SURFACES.length + 3, model.library.length);
    assert.equal(new Set(model.library.map(piece => piece.key)).size, model.library.length);
    for (const entry of model.catalog.filter(p => p.legacySurface <= 0)) assert(families.has(family(entry)));
    for (const id of [38, 58, 60, 62, 101, 103]) assert(model.library.some(p => p.id === id));
    assert.equal(model.library.filter(p => p.name === 'Highway transition').length, 1);
    for (const [id, physical, name] of [[151, 74, 'Palm tree'], [152, 72, 'Cactus'], [153, 71, 'Pine tree']]) {
        const entry = model.catalog.find(piece => piece.id === id);
        assert.equal(entry.physical, physical); assert.equal(entry.name, name);
        assert.equal(model.library.find(piece => piece.id === id).name, name);
    }
});
test('checkpoints preserve colors, all surfaces and directions across CSTRK and clipboard transforms', () => {
    const pieces = [[model.BLUE_CHECKPOINT_ID, 'Blue checkpoint', model.CHECKPOINT_VERSION, 1],
        [model.RED_CHECKPOINT_ID, 'Red checkpoint', model.CHECKPOINT_VERSION, 1],
        [model.COMBINED_CHECKPOINT_ID, 'Blue / red checkpoint', model.COMBINED_CHECKPOINT_VERSION, 1],
        [model.SLALOM_BLUE_CHECKPOINT_ID, 'Slalom with blue checkpoint', model.SLALOM_CHECKPOINT_VERSION, 4],
        [model.SLALOM_RED_CHECKPOINT_ID, 'Slalom with red checkpoint', model.SLALOM_CHECKPOINT_VERSION, 4],
        [model.SLALOM_COMBINED_CHECKPOINT_ID, 'Slalom with blue / red checkpoint', model.SLALOM_CHECKPOINT_VERSION, 4]];
    for (const [id, name, introduction, group] of pieces) {
        const entry = model.library.find(piece => piece.id === id);
        assert.equal(entry.name, name); assert.equal(entry.group, group); assert.equal(entry.decoration, false);
        assert.deepEqual(entry.surfaces, [0, 1, 2]); assert(model.isCheckpoint(id)); assert(!model.isCropField(id));
        for (const surface of entry.surfaces) for (let direction = 0; direction < 4; direction++) {
            const doc = new model.Document(4, 4), variant = model.pieceVariant(entry, direction);
            const object = doc.place(variant.piece.id, 1, 1, surface, variant.rotation);
            assert.equal(object.id, id); assert.equal(object.surface, surface); assert.equal(object.rotation, direction);
            assert.deepEqual([object.width, object.height, object.mask], [1, 1, 1]);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
            const clip = doc.copyRegion({ x: 1, y: 1, width: 1, height: 1 });
            for (const axis of ['horizontal', 'vertical']) {
                const flipped = model.flipClipboard(clip, axis);
                assert.equal(flipped.objects[0].id, id); assert.equal(flipped.objects[0].surface, surface);
                assert.deepEqual(model.flipClipboard(flipped, axis), clip);
            }
            const rotated = model.rotateClipboard(clip, 1);
            assert.equal(rotated.objects[0].id, id); assert.equal(rotated.objects[0].surface, surface);
            assert.equal(rotated.objects[0].rotation, (direction + 1) % 4);
            const older = model.encodeCstrk(doc);
            new DataView(older.buffer).setUint16(8, introduction - 1, true);
            const requiredVersion = new RegExp('checkpoints require.*v' + introduction);
            assert.throws(() => model.decodeCstrk(older), requiredVersion);
            doc.version = introduction;
            const firstRevision = model.encodeCstrk(doc);
            assert.equal(new DataView(firstRevision.buffer).getUint16(8, true), introduction);
            const upgraded = model.decodeCstrk(firstRevision);
            assert.equal(upgraded.version, model.VERSION); assert.deepEqual(upgraded.objects, doc.objects);
            doc.version = introduction - 1;
            assert.throws(() => model.encodeCstrk(doc), requiredVersion);
        }
        if (model.isSlalomCheckpoint(id)) {
            const doc = new model.Document(4, 4);
            assert.throws(() => doc.place(id, 1, 1, 0, 0, 0, 1), /cannot include a tunnel/);
        }
        const oldDoc = new model.Document(4, 4); oldDoc.version = introduction - 1;
        assert.throws(() => oldDoc.place(id, 1, 1), new RegExp('checkpoints require.*v' + introduction));
    }
    assert(!model.isCheckpoint(1)); assert(!model.isCheckpoint(model.VINE_FIELD_ID));
});
test('directions select native artwork and rotate remaining symmetric variations', () => {
    const piece = id => model.catalog.find(p => p.id === id);
    for (const [id, expected] of [[111, [111, 112, 113, 114]], [1, [1, 180, 179, 181]], [7, [7, 9, 8, 6]]]) {
        assert.deepEqual([0, 1, 2, 3].map(direction => model.pieceVariant(piece(id), direction).piece.id), expected);
    }
    const eastLoop = model.pieceVariant(piece(64), 1);
    assert.equal(eastLoop.piece.id, 65); assert.equal(eastLoop.rotation, 0);
    assert.deepEqual(model.rotatedFootprint(eastLoop.piece, eastLoop.rotation), { width: 2, height: 1, mask: 3 });
    const southLoop = model.pieceVariant(piece(64), 2);
    assert.equal(southLoop.piece.id, 64); assert.equal(southLoop.rotation, 2);
    const eastTurn = model.pieceVariant(piece(11), 1);
    assert.equal(eastTurn.piece.id, 13); assert.equal(eastTurn.rotation, 0);
    assert.deepEqual(model.rotatedFootprint(eastTurn.piece, eastTurn.rotation), { width: 2, height: 2, mask: 6 });
});
test('symmetric pieces share canonical artwork without changing saved placement', () => {
    const symmetricExamples = [4, 64, 66, 68, 83, 34, 103, 99, 101, 109, 115, 61, 60, 85];
    const symmetricModels = new Set(symmetricExamples.map(id => model.catalog.find(piece => piece.id === id).physical));
    const catalogBefore = JSON.parse(JSON.stringify(model.catalog));
    for (const entry of model.catalog.filter(piece => symmetricModels.has(piece.physical))) {
        for (let rotation = 0; rotation < 4; rotation++) {
            const display = model.pieceDisplayVariant(entry, rotation);
            const reversed = model.pieceDisplayVariant(entry, (rotation + 2) % 4);
            assert.equal(display.piece.id, reversed.piece.id, entry.name + ': opposite directions share artwork');
            assert.equal(display.rotation, reversed.rotation);
            assert.deepEqual(model.rotatedFootprint(display.piece, display.rotation), model.rotatedFootprint(entry, rotation));
            for (const surface of entry.surfaces) {
                const doc = new model.Document(4, 4);
                doc.place(entry.id, 1, 1, surface, rotation);
                const before = doc.snapshot(), saved = model.encodeCstrk(doc);
                model.pieceDisplayVariant(entry, rotation);
                assert.deepEqual(doc.snapshot(), before);
                assert.deepEqual(model.encodeCstrk(doc), saved);
            }
        }
    }
    assert.deepEqual(model.catalog, catalogBefore);
    // Cover every symmetric family, including multi-route and elevated artwork.
    const canonicalIds = [4, 34, 60, 62, 64, 66, 68, 83, 85, 99, 101, 103, 109, 115];
    assert.equal(new Set(canonicalIds.map(id => model.catalog.find(piece => piece.id === id).physical)).size, symmetricModels.size);
    for (const id of canonicalIds) {
        const canonical = model.catalog.find(piece => piece.id === id);
        const variants = model.catalog.filter(piece => piece.group === canonical.group && piece.physical === canonical.physical &&
            !model.isSlalomCheckpoint(piece.id));
        for (const entry of variants) for (let rotation = 0; rotation < 4; rotation++) {
            const display = model.pieceDisplayVariant(entry, rotation);
            assert.equal(display.piece.id, id, entry.name + ': every native variant uses the canonical image');
            assert.equal(display.rotation, (entry.rotation + rotation) % 2);
        }
    }
});
test('display variants preserve absolute direction and projected connector positions', () => {
    const symmetricModels = new Set([1, 27, 28, 30, 31, 18, 19, 20, 22, 11, 34, 4, 5, 35]);
    const rotatedModels = new Set([0, 2, 3, 6, 7, 8, 9, 10, 29, 23, 24, 25, 26]);
    for (const entry of model.catalog) for (let rotation = 0; rotation < 4; rotation++) {
        const display = model.pieceDisplayVariant(entry, rotation);
        if (entry.physical === 12) {
            assert.equal(display.piece.id, 74);
            assert.equal(display.rotation, 0);
        } else if (!symmetricModels.has(entry.physical)) {
            const direction = (entry.rotation + rotation) % 4;
            assert.equal((display.piece.rotation + display.rotation) % 4, direction);
            if (rotatedModels.has(entry.physical)) {
                const canonical = model.library.find(piece => piece.group === entry.group && piece.physical === entry.physical);
                assert.equal(display.piece.id, canonical.id);
                assert.equal(display.rotation, direction);
            } else {
                const native = model.catalog.find(piece => piece.group === entry.group && piece.physical === entry.physical &&
                    piece.legacySurface <= 0 && piece.rotation === direction);
                if (native) {
                    assert.equal(display.piece.id, native.id);
                    assert.equal(display.rotation, 0);
                }
            }
            assert(display.piece.legacySurface <= 0, 'independent surface tint starts from neutral native artwork');
            assert.deepEqual(model.rotatedFootprint(display.piece, display.rotation), model.rotatedFootprint(entry, rotation));
        }
    }
    for (const [id, rotation, expectedId, expectedRotation] of [[38, 2, 39, 0], [58, 2, 59, 0], [97, 2, 98, 0], [106, 2, 107, 0],
        [117, 1, 120, 0], [121, 3, 122, 0], [17, 2, 7, 2], [134, 2, 1, 2], [54, 0, 53, 2], [55, 0, 53, 1]]) {
        const entry = model.catalog.find(piece => piece.id === id);
        assert.deepEqual(model.pieceDisplayVariant(entry, rotation), { piece: model.catalog.find(piece => piece.id === expectedId), rotation: expectedRotation });
        const doc = new model.Document(4, 4);
        doc.place(id, 1, 1, 2, rotation);
        const before = doc.snapshot(), saved = model.encodeCstrk(doc);
        model.pieceDisplayVariant(entry, rotation);
        assert.deepEqual(doc.snapshot(), before);
        assert.deepEqual(model.encodeCstrk(doc), saved);
    }
});
test('every library direction preserves the placement footprint and saved track data', () => {
    for (const entry of model.library) for (let direction = 0; direction < 4; direction++) {
        const { piece, rotation } = model.pieceVariant(entry, direction);
        assert.equal((piece.rotation + rotation) % 4, entry.rollRamp ? (direction + 2) % 4 : direction);
        const expected = model.rotatedFootprint(entry, direction);
        assert.deepEqual(model.rotatedFootprint(piece, rotation), expected);
        const doc = new model.Document(4, 4), placed = doc.place(piece.id, 1, 1, 0, rotation, entry.lowerSurface ?? 0, entry.tunnelSlalom ?? 0, entry.rollRamp ?? 0, entry.pineCount ?? 0);
        assert.equal(placed.width, expected.width); assert.equal(placed.height, expected.height); assert.equal(placed.mask, expected.mask);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
    }
});
// Selection uses complete occupied objects; sparse footprint holes remain free.
function clipboardFixture() {
    const doc = new model.Document(16, 10);
    doc.place(101, 2, 2, 2, 0, 1);
    doc.place(115, 4, 2, 1, 0, 0, 1);
    doc.place(85, 6, 2, 0, 0, 0, 0, 1);
    doc.place(5, 10, 4);
    doc.history = []; doc.future = [];
    return doc;
}
function terrainSnapshot(doc) {
    return { vertices: Array.from(doc.vertices), cells: doc.cells.map(cell => ({ ...cell })) };
}
test('rectangular selection expands complete sparse and neighboring multi-tile objects', () => {
    const doc = new model.Document(10, 8);
    doc.place(10, 2, 2); // Only NE and SW cells of this big turn are occupied.
    doc.place(5, 2, 2); // Its free NW corner can contain an independent road.
    doc.place(64, 3, 3); // Its free SE corner starts a two-tile loop.
    doc.place(4, 8, 7);
    const before = doc.snapshot(), history = doc.history.length;
    const selected = doc.selection({ x: 3, y: 2, width: 1, height: 1 });
    assert.deepEqual({ x: selected.x, y: selected.y, width: selected.width, height: selected.height },
        { x: 2, y: 2, width: 2, height: 3 });
    assert.deepEqual(selected.objects.map(object => object.id).sort((a, b) => a - b), [5, 10, 64]);
    assert.notEqual(selected.objects[0], doc.objects[0], 'selection objects are detached from the document');
    assert.deepEqual(doc.snapshot(), before);
    assert.equal(doc.history.length, history);
    const emptyCorner = new model.Document(6, 6); emptyCorner.place(10, 2, 2);
    assert.equal(emptyCorner.selection({ x: 2, y: 2, width: 1, height: 1 }).objects.length, 0);
    assert.equal(doc.selection({ x: 8, y: 7, width: 1, height: 1 }).objects[0].id, 4);
    assert.equal(doc.selection({ x: 9, y: 7, width: 1, height: 1 }).objects.length, 0);
    assert.throws(() => doc.selection({ x: 9, y: 7, width: 2, height: 1 }));
    assert.throws(() => doc.selection({ x: 1, y: 1, width: 0, height: 1 }));
    assert.deepEqual(doc.snapshot(), before);
});
test('copy retains rectangular blank spacing, materials and stunt variants without editing', () => {
    const doc = clipboardFixture(), before = doc.snapshot();
    const clip = doc.copyRegion({ x: 1, y: 1, width: 11, height: 5 });
    assert.equal(clip.width, 11); assert.equal(clip.height, 5);
    assert.deepEqual(clip.objects.map(object => [object.id, object.x, object.y]),
        [[101, 1, 1], [115, 3, 1], [85, 5, 1], [5, 9, 3]]);
    assert.equal(clip.objects[0].surface, 2); assert.equal(clip.objects[0].lowerSurface, 1);
    assert.equal(clip.objects[1].tunnelSlalom, 1); assert.equal(clip.objects[2].rollRamp, 1);
    assert(Object.isFrozen(clip)); assert(Object.isFrozen(clip.objects));
    assert(clip.objects.every(object => Object.isFrozen(object)));
    assert.throws(() => { clip.objects[0].x = 9; }, TypeError);
    assert.throws(() => { clip.objects.push({}); }, TypeError);
    assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, 0);
    doc.objects[0].surface = 0;
    assert.equal(clip.objects[0].surface, 2, 'clipboard must outlive later source edits');
    const target = new model.Document(20, 12), terrain = terrainSnapshot(target), targetBefore = target.snapshot();
    const preview = target.pastePreview(clip, 3, 4);
    assert.deepEqual(preview.map(object => [object.id, object.x, object.y]),
        [[101, 4, 5], [115, 6, 5], [85, 8, 5], [5, 12, 7]]);
    assert.deepEqual(target.snapshot(), targetBefore); assert.equal(target.history.length, 0);
    const placed = target.pasteRegion(clip, 3, 4);
    assert.deepEqual(placed, preview); assert.equal(target.history.length, 1);
    assert.deepEqual(terrainSnapshot(target), terrain);
    assert.deepEqual(model.decodeCstrk(model.encodeCstrk(target)).snapshot(), target.snapshot());
});
test('cut and each repeated paste are atomic undo steps and never change terrain', () => {
    const doc = clipboardFixture(), before = doc.snapshot(), terrain = terrainSnapshot(doc);
    const clip = doc.cutRegion({ x: 1, y: 1, width: 7, height: 4 });
    assert.equal(clip.objects.length, 3); assert.equal(doc.objects.length, 1);
    assert.equal(doc.history.length, 1); assert.deepEqual(terrainSnapshot(doc), terrain);
    const cut = doc.snapshot();
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), cut);
    const target = new model.Document(24, 12), empty = target.snapshot();
    target.pasteRegion(clip, 0, 0); const once = target.snapshot();
    target.pasteRegion(clip, 10, 5); const twice = target.snapshot();
    assert.equal(target.history.length, 2); assert.equal(target.objects.length, 6);
    assert(target.undo()); assert.deepEqual(target.snapshot(), once);
    assert(target.undo()); assert.deepEqual(target.snapshot(), empty);
    assert(target.redo()); assert(target.redo()); assert.deepEqual(target.snapshot(), twice);
    const blank = new model.Document(3, 3), blankBefore = blank.snapshot();
    assert.equal(blank.cutRegion({ x: 0, y: 0, width: 3, height: 3 }).objects.length, 0);
    assert.deepEqual(blank.snapshot(), blankBefore); assert.equal(blank.history.length, 0);
});
test('paste validation is atomic for bounds, occupied cells and incompatible terrain', () => {
    const source = new model.Document(4, 2); source.place(4, 0, 0); source.place(4, 2, 0);
    const clip = source.copyRegion({ x: 0, y: 0, width: 4, height: 2 });
    const target = new model.Document(12, 8); target.place(5, 6, 3); target.history = [];
    const before = target.snapshot();
    for (const [x, y] of [[4, 3], [10, 3], [-1, 0], [1, 7]]) {
        assert.throws(() => target.pastePreview(clip, x, y));
        assert.throws(() => target.pasteRegion(clip, x, y));
        assert.deepEqual(target.snapshot(), before);
        assert.equal(target.history.length, 0); assert.equal(target.pending, null);
    }
    const bumpy = new model.Document(12, 8);
    bumpy.vertices[3 * 13 + 7] = 1; // The second road would sit on an outer hill corner.
    const bumpyBefore = bumpy.snapshot();
    assert.throws(() => bumpy.pastePreview(clip, 4, 3));
    assert.throws(() => bumpy.pasteRegion(clip, 4, 3));
    assert.deepEqual(bumpy.snapshot(), bumpyBefore); assert.equal(bumpy.history.length, 0);
    const padded = new model.Document(4, 2); padded.place(4, 0, 0);
    const paddedClip = padded.copyRegion({ x: 0, y: 0, width: 4, height: 2 });
    assert.throws(() => target.pasteRegion(paddedClip, 9, 0), 'blank trailing spacing still belongs to the selection');
});
test('paste adapts every element to destination terrain without copying source landscape', () => {
    const source = new model.Document(4, 2); source.place(4, 0, 0, 1); source.place(4, 2, 0, 2);
    source.paint(0, 0, 3);
    const clip = source.copyRegion({ x: 0, y: 0, width: 3, height: 1 });
    const target = new model.Document(8, 6);
    for (let y = 0; y <= target.height; y++) for (let x = 0; x <= target.width; x++)
        target.vertices[y * 9 + x] = Math.min(x, 4);
    const before = terrainSnapshot(target), clipBefore = JSON.stringify(clip);
    const preview = target.pastePreview(clip, 1, 2);
    assert.deepEqual(preview.map(object => [object.baseHeight, object.slopeX, object.slopeY, object.surface]),
        [[1, 1, 0, 1], [3, 1, 0, 2]]);
    target.pasteRegion(clip, 1, 2);
    assert.deepEqual(terrainSnapshot(target), before);
    assert.equal(JSON.stringify(clip), clipBefore);
    assert.deepEqual(target.validate(), []);
    const imported = new model.Document(8, 6);
    imported.vertices.set(target.vertices);
    const scenery = new model.Document(8, 6).place(154, 1, 1);
    imported.objects.push({ ...scenery, baseHeight: 1, slopeX: 1 });
    assert.deepEqual(imported.validate(), []);
    const sceneryClip = imported.copyRegion({ x: 1, y: 1, width: 1, height: 1 });
    assert.throws(() => target.placement(154, 2, 4), /level ground/);
    assert.equal(target.pastePreview(sceneryClip, 2, 4)[0].baseHeight, 2,
        'a valid imported slope placement remains movable through the clipboard');
});
test('whole-block flips move objects and blank spacing without mutating source or clipboard', () => {
    const doc = clipboardFixture(), before = doc.snapshot();
    const clip = doc.copyRegion({ x: 1, y: 1, width: 11, height: 5 }), saved = JSON.stringify(clip);
    const horizontal = model.flipClipboard(clip, 'horizontal');
    const vertical = model.flipClipboard(clip, 'vertical');
    assert.notEqual(horizontal, clip); assert.notEqual(vertical, clip);
    assert.deepEqual(horizontal.objects.map(object => [object.x, object.y]), [[9, 1], [7, 1], [5, 1], [1, 3]]);
    assert.deepEqual(vertical.objects.map(object => [object.x, object.y]), [[1, 3], [3, 3], [5, 2], [9, 1]]);
    for (const flipped of [horizontal, vertical]) {
        assert.equal(flipped.width, clip.width); assert.equal(flipped.height, clip.height);
        assert(Object.isFrozen(flipped)); assert(flipped.objects.every(object => Object.isFrozen(object)));
        assert.equal(flipped.objects[0].lowerSurface, 1);
        assert.equal(flipped.objects[1].tunnelSlalom, 1); assert.equal(flipped.objects[2].rollRamp, 1);
        const target = new model.Document(20, 12);
        target.pasteRegion(flipped, 2, 2);
        assert.deepEqual(target.validate(), []);
    }
    assert.equal(JSON.stringify(clip), saved); assert.deepEqual(doc.snapshot(), before);
});
test('block flips reflect stock handed pieces and the barrel launch direction', () => {
    // Expectations follow the native road connectors and bank entry/exit types.
    // Compare physical kind and absolute yaw so native and stored rotations are equivalent.
    const examples = [
        [7, 2, 3, 2, 1], [11, 3, 3, 3, 1], [106, 21, 3, 21, 1], [53, 26, 3, 26, 1],
        [44, 24, 0, 24, 2], [40, 23, 0, 23, 2], [49, 25, 2, 25, 0],
        [75, 7, 0, 7, 2], [87, 9, 0, 9, 2], [117, 33, 0, 33, 2], [121, 32, 0, 32, 2],
        [60, 4, 0, 4, 0], [1, 0, 0, 0, 2], [38, 16, 0, 16, 2],
        [70, 29, 0, 29, 2], [111, 10, 0, 10, 2]
    ];
    for (const [id, horizontalKind, horizontalYaw, verticalKind, verticalYaw] of examples) {
        const doc = new model.Document(8, 8); doc.place(id, 3, 3, 1);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 6, height: 6 });
        for (const [axis, kind, yaw] of [['horizontal', horizontalKind, horizontalYaw], ['vertical', verticalKind, verticalYaw]]) {
            const flipped = model.flipClipboard(clip, axis), object = flipped.objects[0];
            const entry = model.catalog.find(piece => piece.id === object.id);
            assert.equal(entry.physical, kind, id + ': ' + axis + ' changes native handedness');
            const actualYaw = (entry.rotation + object.rotation) % 4;
            assert.equal(entry.physical === 4 || entry.physical === 5 ? actualYaw % 2 : actualYaw,
                yaw, id + ': ' + axis + ' reflects road connectors and banking');
            assert.equal(object.surface, 1);
            assert.equal(entry.group, model.catalog.find(piece => piece.id === id).group);
        }
    }
    for (const id of [38, 58]) {
        const doc = new model.Document(6, 6); doc.place(id, 2, 2);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 4, height: 4 });
        for (const axis of ['horizontal', 'vertical']) {
            const mirrored = model.flipClipboard(clip, axis).objects[0];
            const family = id === 38 ? [36, 37, 38, 39] : [56, 57, 58, 59];
            assert(family.includes(mirrored.id), 'same physical ramp model must retain its construction family');
        }
    }
    const xDirection = [0, -1, 0, 1], yDirection = [1, 0, -1, 0];
    for (const id of [85, 86]) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(8, 8); doc.place(id, 3, 3, 0, rotation, 0, 0, 1);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 6, height: 6 });
        const before = (model.catalog.find(piece => piece.id === id).rotation + rotation) % 4;
        for (const axis of ['horizontal', 'vertical']) {
            const object = model.flipClipboard(clip, axis).objects[0];
            const after = (model.catalog.find(piece => piece.id === object.id).rotation + object.rotation) % 4;
            assert.equal(xDirection[after], axis === 'horizontal' ? -xDirection[before] || 0 : xDirection[before]);
            assert.equal(yDirection[after], axis === 'vertical' ? -yDirection[before] || 0 : yDirection[before]);
            assert.equal(object.rollRamp, 1);
        }
    }
});
test('two whole-block flips restore every native object and stored rotation exactly', () => {
    for (const entry of model.catalog) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(8, 8); doc.place(entry.id, 3, 3, 2, rotation);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 6, height: 6 }), before = JSON.stringify(clip);
        for (const axis of ['horizontal', 'vertical']) {
            const once = model.flipClipboard(clip, axis);
            assert.deepEqual(model.flipClipboard(once, axis), clip, entry.id + ': ' + rotation + ' ' + axis);
            const source = clip.objects[0], reflected = once.objects[0];
            const cells = model.occupied(source).map(([x, y]) => [
                axis === 'horizontal' ? clip.width - 1 - x : x,
                axis === 'vertical' ? clip.height - 1 - y : y
            ]).map(cell => cell.join(',')).sort();
            assert.deepEqual(model.occupied(reflected).map(cell => cell.join(',')).sort(), cells,
                entry.id + ': mirrored occupancy must include the same free corners');
        }
        assert.equal(JSON.stringify(clip), before);
    }
});
test('whole-block quarter turns rotate the layout, directions and paste preview together', () => {
    const doc = new model.Document(6, 5);
    doc.place(101, 1, 1, 2, 0, 1);
    doc.place(115, 1, 2, 1, 0, 0, 1);
    doc.place(85, 3, 1, 0, 0, 0, 0, 1);
    doc.history = []; doc.future = [];
    const before = doc.snapshot(), clip = doc.copyRegion({ x: 1, y: 1, width: 3, height: 2 });
    const saved = JSON.stringify(clip), clockwise = model.rotateClipboard(clip, 1), counterclockwise = model.rotateClipboard(clip, -1);
    assert.deepEqual([clockwise.width, clockwise.height], [2, 3]);
    assert.deepEqual([counterclockwise.width, counterclockwise.height], [2, 3]);
    assert.deepEqual(clockwise.objects.map(object => [object.id, object.x, object.y, object.rotation, object.width, object.height]),
        [[101, 1, 0, 1, 1, 1], [115, 0, 0, 1, 1, 1], [85, 0, 2, 1, 2, 1]]);
    assert.deepEqual(counterclockwise.objects.map(object => [object.id, object.x, object.y, object.rotation, object.width, object.height]),
        [[101, 0, 2, 3, 1, 1], [115, 1, 2, 3, 1, 1], [85, 0, 0, 3, 2, 1]]);
    for (const rotated of [clockwise, counterclockwise]) {
        assert(Object.isFrozen(rotated)); assert(Object.isFrozen(rotated.objects));
        assert(rotated.objects.every(object => Object.isFrozen(object)));
        assert.equal(rotated.objects[0].surface, 2); assert.equal(rotated.objects[0].lowerSurface, 1);
        assert.equal(rotated.objects[1].surface, 1); assert.equal(rotated.objects[1].tunnelSlalom, 1);
        assert.equal(rotated.objects[2].rollRamp, 1);
    }
    assert.deepEqual(model.flipClipboard(clockwise, 'horizontal'),
        model.rotateClipboard(model.flipClipboard(clip, 'vertical'), 1));
    assert.notDeepEqual(model.flipClipboard(clockwise, 'horizontal'),
        model.rotateClipboard(model.flipClipboard(clip, 'horizontal'), 1), 'rotation and reflection must compose in the requested order');
    assert.equal(JSON.stringify(clip), saved); assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, 0);
    const target = new model.Document(8, 8), empty = target.snapshot();
    const preview = target.pastePreview(clockwise, 4, 3);
    assert.deepEqual(target.snapshot(), empty); assert.equal(target.history.length, 0);
    assert.deepEqual(target.pasteRegion(clockwise, 4, 3), preview);
    const pasted = target.snapshot();
    assert.equal(target.history.length, 1); assert.deepEqual(target.validate(), []);
    assert.deepEqual(model.decodeCstrk(model.encodeCstrk(target)).snapshot(), pasted);
    assert(target.undo()); assert.deepEqual(target.snapshot(), empty);
    assert(target.redo()); assert.deepEqual(target.snapshot(), pasted);
});
test('clipboard rotations preserve every native footprint and restore exact objects after a full turn', () => {
    for (const entry of model.catalog) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(8, 8); doc.place(entry.id, 3, 3, 2, rotation);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 6, height: 5 }), before = JSON.stringify(clip);
        for (const amount of [1, -1]) {
            const rotated = model.rotateClipboard(clip, amount), object = rotated.objects[0];
            assert.deepEqual([rotated.width, rotated.height], [clip.height, clip.width]);
            assert.equal(object.id, entry.id, 'quarter turns retain the native piece family');
            assert.equal(object.rotation, (rotation + amount + 4) % 4);
            const cells = model.occupied(clip.objects[0]).map(([x, y]) => amount === 1
                ? [clip.height - 1 - y, x] : [y, clip.width - 1 - x]).map(cell => cell.join(',')).sort();
            assert.deepEqual(model.occupied(object).map(cell => cell.join(',')).sort(), cells,
                entry.id + ': ' + rotation + ': quarter turn must rotate sparse occupied cells');
            assert.deepEqual(model.rotateClipboard(rotated, -amount), clip);
        }
        let fullTurn = clip;
        for (let turn = 0; turn < 4; turn++) fullTurn = model.rotateClipboard(fullTurn, 1);
        assert.deepEqual(fullTurn, clip); assert.equal(JSON.stringify(clip), before);
    }
    for (const id of [85, 86]) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(6, 6); doc.place(id, 2, 2, 0, rotation, 0, 0, 1);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 4, height: 4 });
        for (const amount of [1, -1]) {
            const object = model.rotateClipboard(clip, amount).objects[0];
            assert.equal(object.id, id); assert.equal(object.rotation, (rotation + amount + 4) % 4);
            assert.equal(object.rollRamp, 1);
        }
    }
});
test('clipboard rotation preserves graded planes and rejects invalid requests without mutation', () => {
    for (const descending of [false, true]) {
        const doc = new model.Document(8, 6);
        for (let y = 0; y <= doc.height; y++) for (let x = 0; x <= doc.width; x++)
            doc.vertices[y * 9 + x] = descending ? Math.max(0, 4 - y) : Math.min(x, 4);
        doc.place(64, 2, 1, 2); doc.place(5, 3, 3, 1);
        const clip = doc.copyRegion({ x: 1, y: 1, width: 4, height: 4 }), before = JSON.stringify(clip);
        for (const amount of [1, -1]) {
            const rotated = model.rotateClipboard(clip, amount);
            for (let index = 0; index < clip.objects.length; index++) {
                const source = clip.objects[index], target = rotated.objects[index];
                for (const x of [0, source.width]) for (const y of [0, source.height]) {
                    const [u, v] = amount === 1 ? [source.height - y, x] : [y, source.width - x];
                    assert.equal(target.baseHeight + u * target.slopeX + v * target.slopeY,
                        source.baseHeight + x * source.slopeX + y * source.slopeY,
                        'each rotated terrain-plane corner keeps its original height');
                }
            }
            assert.deepEqual(model.rotateClipboard(rotated, -amount), clip);
        }
        for (const amount of [undefined, null, '1', NaN, Infinity, -Infinity, .5, Number.MAX_SAFE_INTEGER + 1])
            assert.throws(() => model.rotateClipboard(clip, amount));
        assert.throws(() => model.rotateClipboard(null, 1));
        assert.deepEqual(model.rotateClipboard(clip, 0), clip);
        assert.deepEqual(model.rotateClipboard(clip, 4), clip);
        assert.deepEqual(model.rotateClipboard(clip, 5), model.rotateClipboard(clip, 1));
        assert.deepEqual(model.rotateClipboard(clip, -5), model.rotateClipboard(clip, -1));
        assert.equal(JSON.stringify(clip), before);
    }
});
test('whole-track reflections preserve a connected route through opposite chicanes', () => {
    const validation = require('../../src/restunts/platform/wasm/track-editor-validation.js');
    const doc = new model.Document(24, 16), left = 2, right = 20, top = 2, bottom = 13;
    for (const [id, x, y] of [[6, left, top], [7, right, top], [8, left, bottom], [9, right, bottom]])
        doc.place(id, x, y);
    for (let x = left + 1; x < right; x++) { doc.place(5, x, top); doc.place(5, x, bottom); }
    for (let y = top + 1; y < bottom; y++) {
        doc.place(y === 8 ? 1 : 4, left, y);
        if (y < 4 || y >= 8) doc.place(4, right, y);
    }
    doc.place(60, right - 1, 4); doc.place(62, right - 1, 6);
    const original = validation.validateRoute(doc);
    assert.equal(original.status, 0, original.message);
    const clip = doc.copyRegion({ x: 0, y: 0, width: doc.width, height: doc.height });
    for (const axes of [['horizontal'], ['vertical'], ['horizontal', 'vertical']]) {
        const reflected = axes.reduce((value, axis) => model.flipClipboard(value, axis), clip);
        const target = new model.Document(doc.width, doc.height);
        target.pasteRegion(reflected, 0, 0);
        const actual = validation.validateRoute(model.decodeCstrk(model.encodeCstrk(target)));
        assert.equal(actual.status, 0, axes.join('/') + ': ' + actual.message);
        assert.equal(actual.pieces, original.pieces);
    }
});
test('terrain reaches four levels and propagates all corner slopes', () => {
    const doc = new model.Document();
    for (let i = 0; i < 8; i++) doc.raise(45, 45);
    assert.equal(doc.vertices[45 * 91 + 45], 4);
    assert.equal(doc.vertices[45 * 91 + 44], 3);
    assert.equal(doc.vertices[43 * 91 + 43], 2);
    assert.deepEqual(doc.validate(), []);
    doc.raise(45, 45, -1);
    assert.equal(doc.vertices[45 * 91 + 45], 3);
});
test('original hill profiles preserve native slope and corner classifications at every level', () => {
    const profiles = [[7, [1, 1, 0, 0]], [8, [1, 0, 0, 1]], [9, [0, 0, 1, 1]], [10, [0, 1, 1, 0]],
        [11, [1, 0, 0, 0]], [12, [0, 0, 0, 1]], [13, [0, 0, 1, 0]], [14, [0, 1, 0, 0]],
        [15, [1, 1, 0, 1]], [16, [1, 0, 1, 1]], [17, [0, 1, 1, 1]], [18, [1, 1, 1, 0]]];
    const maximumLevel = 4, expected = new Map();
    for (let base = 0; base < maximumLevel; base++) for (const [terrain, heights] of profiles) {
        const translated = heights.map(height => height + base);
        expected.set(translated.join(','), { terrain, baseLevel: base });
    }
    for (let level = 0; level <= maximumLevel; level++)
        expected.set([level, level, level, level].join(','), { terrain: level ? 6 : 0, baseLevel: level });
    for (let nw = 0; nw <= maximumLevel; nw++) for (let ne = 0; ne <= maximumLevel; ne++) {
        for (let se = 0; se <= maximumLevel; se++) for (let sw = 0; sw <= maximumLevel; sw++) {
            const heights = [nw, ne, se, sw], profile = expected.get(heights.join(',')) || null;
            assert.deepEqual(model.terrainProfile(heights), profile);
            const doc = new model.Document(1, 1); doc.vertices.set([nw, ne, sw, se]);
            if (profile) assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
            else assert.throws(() => model.encodeCstrk(doc), /Terrain/);
        }
    }
    assert.equal(expected.size, 53);
    for (const invalid of [null, [], [0, 0, 0], [0, .5, 0, 0], [0, 0, 0, 5]]) assert.equal(model.terrainProfile(invalid), null);
});
test('terrain edits produce only original profiles and resolve diagonal islands symmetrically', () => {
    const doc = new model.Document(8, 8);
    const assertProfiles = () => {
        for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++)
            assert(model.terrainProfile(doc.tileHeights(x, y)), 'every tile has an original hill profile');
        assert.deepEqual(doc.validate(), []);
    };
    doc.raise(3, 3); doc.raise(4, 4); assertProfiles();
    assert.deepEqual(doc.tileHeights(3, 3), [1, 1, 1, 1]);
    doc.raise(3, 4, -1); doc.raise(4, 3, -1); assertProfiles();
    assert.deepEqual(doc.tileHeights(3, 3), [0, 0, 0, 0]);
    for (const height of [4, 0, 3, 1, 2]) {
        doc.level(3, 3, height, 0); assertProfiles();
        assert.deepEqual(doc.tileHeights(3, 3), [height, height, height, height]);
    }
    const randomMultiplier = 1664525, randomIncrement = 1013904223;
    let random = 19;
    for (let edit = 0; edit < 100; edit++) {
        random = (Math.imul(random, randomMultiplier) + randomIncrement) >>> 0;
        const x = random % (doc.width + 1), y = (random >>> 8) % (doc.height + 1);
        doc.raise(x, y, random & 1 ? 1 : -1); assertProfiles();
    }
});
const SLOPE_TEST_SIZE = 4, SLOPE_TEST_ORIGIN = 1, SLOPE_MAX_LEVEL = 4;
const SLOPE_DIRECTIONS = [[0, 1], [1, 0], [0, -1], [-1, 0]];
const SLOPE_PLACEMENT_ERROR = /flat ground|straight slope|original hill|support plane/;
const EDITOR_LEVEL_ONLY_IDS = new Set([109, 110, 111, 112, 113, 114,
    ...Array.from({ length: 25 }, (_, index) => 154 + index)]);
const EDITOR_LEVEL_ONLY_ERROR = /can only be built on level ground in the editor/;
function slopeDocument(footprint, slopeX, slopeY, low = 0) {
    const doc = new model.Document(SLOPE_TEST_SIZE, SLOPE_TEST_SIZE);
    const span = slopeX ? footprint.width : footprint.height, grade = slopeX || slopeY;
    for (let y = 0; y <= doc.height; y++) for (let x = 0; x <= doc.width; x++) {
        const distance = (slopeX ? x : y) - SLOPE_TEST_ORIGIN;
        const rise = Math.max(0, Math.min(span, distance));
        doc.vertices[y * (doc.width + 1) + x] = low + (grade > 0 ? rise : span - rise);
    }
    return doc;
}
// Model file admission remains broader than the editor's build controls. Start
// from a legal flat record, then supply the support metadata stored in a file.
function importSlopePiece(doc, id, surface = 0, rotation = 0, lowerSurface = 0) {
    const flat = new model.Document(doc.width, doc.height);
    const object = flat.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation, lowerSurface);
    const heights = doc.tileHeights(object.x, object.y);
    object.baseHeight = heights[0]; object.slopeX = heights[1] - heights[0]; object.slopeY = heights[3] - heights[0];
    doc.objects.push(object);
    return object;
}
test('buildable library families fit straight slopes in every element and slope direction', () => {
    for (const entry of model.library) for (let direction = 0; direction < SLOPE_DIRECTIONS.length; direction++) {
        const { piece, rotation } = model.pieceVariant(entry, direction), footprint = model.rotatedFootprint(piece, rotation);
        for (const [slopeX, slopeY] of SLOPE_DIRECTIONS) for (const surface of model.SURFACES.keys()) {
            const doc = slopeDocument(footprint, slopeX, slopeY), before = doc.snapshot();
            if (EDITOR_LEVEL_ONLY_IDS.has(piece.id)) {
                assert.throws(() => doc.placement(piece.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation), EDITOR_LEVEL_ONLY_ERROR);
                assert.throws(() => doc.place(piece.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation), EDITOR_LEVEL_ONLY_ERROR);
                assert.deepEqual(doc.snapshot(), before);
                continue;
            }
            const object = doc.place(piece.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation, entry.lowerSurface ?? 0, entry.tunnelSlalom ?? 0, entry.rollRamp ?? 0, entry.pineCount ?? 0);
            assert.equal(object.slopeX, slopeX, entry.name + ': column grade');
            assert.equal(object.slopeY, slopeY, entry.name + ': row grade');
            assert.equal(object.baseHeight, slopeX + slopeY > 0 ? 0 : slopeX ? footprint.width : footprint.height);
            assert.deepEqual(doc.validate(), [], entry.name);
            const placed = doc.snapshot();
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), placed);
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
            assert(doc.redo()); assert.deepEqual(doc.snapshot(), placed);
            assert.throws(() => doc.raise(SLOPE_TEST_ORIGIN + 1, SLOPE_TEST_ORIGIN + 1), /bend/);
            assert.deepEqual(doc.snapshot(), placed, 'a rejected support change is atomic');
        }
    }
});
test('level-only editor pieces remain flat-buildable, importable and removable on slopes', () => {
    const entries = model.catalog.filter(piece => EDITOR_LEVEL_ONLY_IDS.has(piece.id));
    assert.equal(entries.length, EDITOR_LEVEL_ONLY_IDS.size);
    for (const entry of entries) for (let rotation = 0; rotation < SLOPE_DIRECTIONS.length; rotation++) {
        const footprint = model.rotatedFootprint(entry, rotation);
        for (const surface of model.SURFACES.keys()) {
            for (let level = 0; level <= SLOPE_MAX_LEVEL; level++) {
                const flat = new model.Document(SLOPE_TEST_SIZE, SLOPE_TEST_SIZE);
                flat.vertices.fill(level);
                const object = flat.place(entry.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation);
                assert.equal(object.baseHeight, level);
                assert.equal(object.slopeX, 0); assert.equal(object.slopeY, 0);
                assert.deepEqual(flat.validate(), []);
            }
            for (const [slopeX, slopeY] of SLOPE_DIRECTIONS) {
                const doc = slopeDocument(footprint, slopeX, slopeY);
                doc.setNotes('Retain redo'); doc.undo();
                const before = doc.snapshot(), history = doc.history.length, future = doc.future.length;
                assert.throws(() => doc.placement(entry.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation), EDITOR_LEVEL_ONLY_ERROR);
                assert.throws(() => doc.place(entry.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation), EDITOR_LEVEL_ONLY_ERROR);
                assert.deepEqual(doc.snapshot(), before);
                assert.equal(doc.history.length, history); assert.equal(doc.future.length, future);
                const imported = importSlopePiece(doc, entry.id, surface, rotation);
                imported.surface = surface; // Existing scenery may retain a non-neutral road selection.
                assert.equal(imported.slopeX, slopeX); assert.equal(imported.slopeY, slopeY);
                assert.deepEqual(doc.validate(), []);
                const bytes = model.encodeCstrk(doc), loaded = model.decodeCstrk(bytes), original = loaded.snapshot();
                assert.deepEqual(original, doc.snapshot());
                assert.deepEqual(model.encodeCstrk(loaded), bytes);
                assert.deepEqual(loaded.validate(), []);
                assert(loaded.erase(SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN));
                assert.equal(loaded.objects.length, 0); assert.deepEqual(loaded.validate(), []);
                const removed = loaded.snapshot();
                assert(loaded.undo()); assert.deepEqual(loaded.snapshot(), original);
                assert.deepEqual(model.encodeCstrk(loaded), bytes);
                assert(loaded.redo()); assert.deepEqual(loaded.snapshot(), removed);
                assert.throws(() => loaded.place(entry.id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, surface, rotation), EDITOR_LEVEL_ONLY_ERROR);
                assert.deepEqual(loaded.snapshot(), removed);
            }
        }
    }
});
test('stored slope support reaches each legal elevation without changing a multi-tile grade', () => {
    for (const id of [1, 11, 53, 60, 64, 87, 106, 151, 152, 153]) for (let rotation = 0; rotation < SLOPE_DIRECTIONS.length; rotation++) {
        const entry = model.catalog.find(piece => piece.id === id), footprint = model.rotatedFootprint(entry, rotation);
        for (const [slopeX, slopeY] of SLOPE_DIRECTIONS) {
            const span = slopeX ? footprint.width : footprint.height;
            for (let low = 0; low <= SLOPE_MAX_LEVEL - span; low++) {
                const doc = slopeDocument(footprint, slopeX, slopeY, low);
                const object = EDITOR_LEVEL_ONLY_IDS.has(id) ? importSlopePiece(doc, id, 1, rotation)
                    : doc.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN, 1, rotation);
                assert.equal(object.baseHeight, low + (slopeX + slopeY < 0 ? span : 0));
                assert.equal(object.slopeX, slopeX); assert.equal(object.slopeY, slopeY);
                assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
            }
        }
    }
});
test('claimed cells still reject hill corners and discontinuous or changing slope planes', () => {
    for (const heights of [[1, 0, 0, 0], [0, 1, 1, 1]]) {
        const doc = new model.Document(1, 1); doc.vertices.set([heights[0], heights[1], heights[3], heights[2]]);
        for (const id of [1, 4, 7, 38, 66, 151, 152, 153]) assert.throws(() => doc.place(id, 0, 0), SLOPE_PLACEMENT_ERROR);
    }
    for (const heightAtVertex of [(x, y) => Math.max(x, y), x => Math.abs(x - 2), x => Math.min(x, 2)]) {
        const doc = new model.Document(SLOPE_TEST_SIZE, SLOPE_TEST_SIZE);
        for (let y = 0; y <= doc.height; y++) for (let x = 0; x <= doc.width; x++)
            doc.vertices[y * (doc.width + 1) + x] = heightAtVertex(x, y);
        assert.deepEqual(doc.validate(), [], 'the terrain is valid before placing a rigid piece');
        assert.throws(() => doc.place(11, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN), SLOPE_PLACEMENT_ERROR);
    }
});
test('new slope placements require v6 while supported older tracks upgrade before editing', () => {
    const examples = [[1, 1, 0], [7, 1, 0], [11, 1, 0], [53, 0, -1], [66, 1, 0], [87, -1, 0],
        [151, 0, 1], [152, 0, 1], [153, 0, 1]];
    for (const [id, slopeX, slopeY] of examples) {
        const entry = model.catalog.find(piece => piece.id === id), footprint = model.rotatedFootprint(entry, 0);
        const source = slopeDocument(footprint, slopeX, slopeY);
        const placed = EDITOR_LEVEL_ONLY_IDS.has(id) ? importSlopePiece(source, id)
            : source.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN);
        const encoded = model.encodeCstrk(source);
        for (const version of [3, 4, 5]) {
            const invalid = encoded.slice(); new DataView(invalid.buffer).setUint16(8, version, true);
            assert.throws(() => model.decodeCstrk(invalid), /version v6/, entry.name);
            source.version = version; source.objects = [placed];
            assert.throws(() => model.encodeCstrk(source), /version v6/, entry.name);
            source.objects = [];
            assert.throws(() => source.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN), /version v6/, entry.name);
            const loaded = model.decodeCstrk(model.encodeCstrk(source));
            assert.equal(loaded.version, model.VERSION);
            if (EDITOR_LEVEL_ONLY_IDS.has(id)) {
                assert.throws(() => loaded.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN), EDITOR_LEVEL_ONLY_ERROR);
                importSlopePiece(loaded, id);
            } else loaded.place(id, SLOPE_TEST_ORIGIN, SLOPE_TEST_ORIGIN);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(loaded)).snapshot(), loaded.snapshot());
        }
    }
});
test('original hill propagation is identical when the entire edit sequence is rotated', () => {
    const width = 8, stride = width + 1, edits = 100;
    const first = new model.Document(width, width), rotated = new model.Document(width, width);
    const randomMultiplier = 1664525, randomIncrement = 1013904223;
    let random = 41;
    for (let edit = 0; edit < edits; edit++) {
        random = (Math.imul(random, randomMultiplier) + randomIncrement) >>> 0;
        if (edit % 3) {
            const x = random % stride, y = (random >>> 8) % stride, delta = random & 1 ? 1 : -1;
            first.raise(x, y, delta); rotated.raise(width - y, x, delta);
        } else {
            const x = random % width, y = (random >>> 8) % width, level = (random >>> 16) % 5;
            first.level(x, y, level, 0); rotated.level(width - 1 - y, x, level, 0);
        }
        for (let y = 0; y <= width; y++) for (let x = 0; x <= width; x++)
            assert.equal(first.vertices[y * stride + x], rotated.vertices[x * stride + width - y]);
    }
});
test('hill display corners turn through right angles consistently at every orientation and level', () => {
    const cornerCount = 4, profileCount = 1 << cornerCount, maximumLevel = 4;
    const pointKey = point => JSON.stringify(point.map(value => Number(value.toFixed(12))));
    function pathKey(points, closed) {
        const keys = points.map(pointKey), variants = [];
        for (const ordered of [keys, keys.slice().reverse()]) {
            for (let start = 0; start < (closed ? ordered.length : 1); start++)
                variants.push(ordered.slice(start).concat(ordered.slice(0, start)).join(';'));
        }
        return variants.sort()[0];
    }
    const shapeKey = layer => ({ polygons: layer.polygons.map(points => pathKey(points, true)).sort(),
        contours: layer.contours.map(points => pathKey(points, false)).sort() });
    const rotatePoint = ([x, y]) => [1 - y, x];
    for (let base = 0; base < maximumLevel; base++) for (let mask = 1; mask < profileCount - 1; mask++) {
        const heights = Array.from({ length: cornerCount }, (_, corner) => base + !!(mask & (1 << corner)));
        if (!model.terrainProfile(heights)) {
            assert.throws(() => model.terrainDisplayLayers(heights), /terrain display profile/);
            continue;
        }
        const before = heights.slice(), display = model.terrainDisplayLayers(heights);
        assert.equal(display.baseLevel, base); assert.equal(display.layers.length, 1);
        const layer = display.layers[0];
        assert.equal(layer.level, base + .5);
        const highCorners = heights.filter(height => height > base).length;
        for (const points of layer.polygons) for (const point of points)
            assert(point.every(coordinate => coordinate >= 0 && coordinate <= 1));
        if (highCorners === 1 || highCorners === cornerCount - 1) {
            assert.equal(layer.contours.length, 1);
            const [first, elbow, last] = layer.contours[0];
            assert.equal(layer.contours[0].length, 3);
            const firstHorizontal = first[1] === elbow[1], lastHorizontal = last[1] === elbow[1];
            assert(firstHorizontal !== lastHorizontal, 'a corner contains one horizontal and one vertical segment');
            assert(firstHorizontal ? first[0] !== elbow[0] && last[0] === elbow[0] : first[0] === elbow[0] && last[0] !== elbow[0]);
        }
        const rotated = model.terrainDisplayLayers([heights[3], heights[0], heights[1], heights[2]]);
        assert.deepEqual(shapeKey(rotated.layers[0]), shapeKey({ polygons: layer.polygons.map(points => points.map(rotatePoint)),
            contours: layer.contours.map(points => points.map(rotatePoint)) }));
        assert.deepEqual(heights, before);
    }
    assert.deepEqual(model.terrainDisplayLayers([1, 0, 0, 0]).layers[0].contours,
        [[[.5, 0], [.5, .5], [0, .5]]]);
    for (let level = 0; level <= maximumLevel; level++)
        assert.deepEqual(model.terrainDisplayLayers(new Uint8Array(cornerCount).fill(level)), { baseLevel: level, layers: [] });
});
test('neighboring hill display contours join without changing terrain or saved data', () => {
    const doc = new model.Document(8, 8);
    doc.level(3, 3, 4, 0); doc.paint(2, 2, 0, 2, 1);
    const before = doc.snapshot(), saved = model.encodeCstrk(doc);
    function crossings(x, y, axis, boundary) {
        return model.terrainDisplayLayers(doc.tileHeights(x, y)).layers.flatMap(layer => layer.contours.flatMap(points =>
            [points[0], points[points.length - 1]].filter(point => point[axis] === boundary)
                .map(point => JSON.stringify([layer.level, point[1 - axis]])))).sort();
    }
    for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) {
        if (x + 1 < doc.width) assert.deepEqual(crossings(x, y, 0, 1), crossings(x + 1, y, 0, 0));
        if (y + 1 < doc.height) assert.deepEqual(crossings(x, y, 1, 1), crossings(x, y + 1, 1, 0));
    }
    assert.deepEqual(doc.snapshot(), before); assert.deepEqual(model.encodeCstrk(doc), saved);
});
test('hill display rejects unsupported profiles and keeps geometry independent of materials', () => {
    const doc = new model.Document(2, 2);
    doc.raise(1, 1);
    const expected = model.terrainDisplayLayers(doc.tileHeights(0, 0));
    for (let direction = 1; direction <= 4; direction++) {
        doc.paint(0, 0, 0, direction, 1);
        assert.deepEqual(model.terrainDisplayLayers(doc.tileHeights(0, 0)), expected);
    }
    const heights = [1, 0, 0, 0], first = model.terrainDisplayLayers(heights);
    first.layers[0].polygons[0][0][0] = 99;
    assert.deepEqual(model.terrainDisplayLayers(heights).layers[0].polygons[0][0], [0, 0]);
    for (const invalid of [null, [], [0, 0, 0], [0, 0, 0, 5], [0, .5, 0, 0],
        [1, 0, 1, 0], [0, 1, 0, 1], [0, 1, 2, 1], [0, 0, 2, 2]])
        assert.throws(() => model.terrainDisplayLayers(invalid), /terrain display/);
});
test('Level applies each selected surface to the plateau and its generated slopes', () => {
    for (const surface of [0, 1, 2, 3]) for (const height of [1, 2, 3, 4]) {
        const doc = new model.Document(12, 12);
        doc.paint(0, 0, (surface + 1) % 4, 2, (surface + 1) % 4 === model.DEFAULT_CORNER_SURFACE ? 0 : model.DEFAULT_CORNER_SURFACE);
        const before = doc.snapshot(), history = doc.history.length;
        doc.level(4, 4, height, surface);
        assert.deepEqual(doc.tileHeights(4, 4), [height, height, height, height]);
        for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) {
            const corners = [y * 13 + x, y * 13 + x + 1, (y + 1) * 13 + x, (y + 1) * 13 + x + 1];
            const affected = (x === 4 && y === 4) || corners.some(i => doc.vertices[i] !== before.vertices[i]);
            assert.deepEqual(doc.cells[y * 12 + x], affected ? { surface, halfWaterCorner: 0 } : before.cells[y * 12 + x]);
        }
        assert.deepEqual(doc.validate(), []);
        assert.equal(doc.history.length, history + 1);
        const after = doc.snapshot();
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
    }
});
test('Level recolors an existing height, clears Shore, and supports Ground without losing no-op redo', () => {
    const doc = new model.Document(8, 8);
    doc.vertices.fill(3); doc.paint(3, 3, 0, 2);
    const before = doc.snapshot();
    doc.level(3, 3, 3, 2);
    assert.deepEqual(doc.cells[27], { surface: 2, halfWaterCorner: 0 });
    assert.deepEqual(Array.from(doc.vertices), before.vertices);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    doc.redo(); doc.level(3, 3, 0, 1);
    assert.deepEqual(doc.tileHeights(3, 3), [0, 0, 0, 0]);
    assert.deepEqual(doc.cells[27], { surface: 1, halfWaterCorner: 0 });
    assert.deepEqual(doc.validate(), []);
    const flat = new model.Document(2, 2);
    flat.setNotes('future'); flat.undo();
    flat.level(0, 0, 0, 0);
    assert.equal(flat.history.length, 0); assert.equal(flat.canRedo, true);
    flat.level(0, 0, 0, 3);
    assert.deepEqual(flat.cells[0], { surface: 3, halfWaterCorner: 0 });
});
test('Level handles mixed slopes and map edges while Raise and Lower preserve surfaces', () => {
    for (const [x, y] of [[0, 0], [7, 7], [3, 3]]) for (const height of [0, 2, 4]) {
        const doc = new model.Document(8, 8);
        for (let vy = 0; vy <= 8; vy++) for (let vx = 0; vx <= 8; vx++) doc.vertices[vy * 9 + vx] = Math.min(4, Math.max(vx, vy));
        doc.level(x, y, height, 1);
        assert.deepEqual(doc.tileHeights(x, y), [height, height, height, height]);
        assert.deepEqual(doc.validate(), []);
        const cells = doc.cells.map(cell => ({ ...cell }));
        doc.raise(4, 4); doc.raise(4, 4, -1);
        assert.deepEqual(doc.cells, cells);
    }
});
test('Raise and Lower area brushes shift their complete footprint and preserve paint and objects', () => {
    assert.deepEqual(model.RAISE_LOWER_BRUSH_SIZES, [1, 2, 4, 8]);
    for (const size of model.RAISE_LOWER_BRUSH_SIZES) for (const delta of [-1, 1]) {
        const doc = new model.Document(15, 15), base = 2, x = 2, y = 2;
        doc.vertices.fill(base); doc.paint(3, 3, 2, 1, 3); doc.place(4, 12, 12);
        doc.setNotes('Keep terrain materials and track pieces'); doc.history = [];
        const before = doc.snapshot();
        assert(doc.adjustArea(x, y, size, delta));
        for (let row = 0; row <= doc.height; row++) for (let column = 0; column <= doc.width; column++) {
            const inside = column >= x && column <= x + size && row >= y && row <= y + size;
            assert.equal(doc.vertices[doc.vertexIndex(column, row)], base + (inside ? delta : 0));
        }
        assert.deepEqual(doc.cells, before.cells); assert.deepEqual(doc.objects, before.objects);
        assert.equal(doc.notes, before.notes); assert.deepEqual(doc.validate(), []);
        const after = doc.snapshot();
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
        assert.equal(doc.history.length, 1);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
    }
});
test('Raise and Lower brushes clip to edges, clamp heights and retain legal hills', () => {
    for (const size of model.RAISE_LOWER_BRUSH_SIZES) for (const delta of [-1, 1]) {
        for (const [x, y] of [[0, 0], [4, 3], [3, 1], [0, 2]]) {
            const doc = new model.Document(5, 4), base = 2; doc.vertices.fill(base);
            doc.adjustArea(x, y, size, delta);
            for (let row = 0; row <= doc.height; row++) for (let column = 0; column <= doc.width; column++) {
                const inside = column >= x && column <= Math.min(doc.width, x + size) &&
                    row >= y && row <= Math.min(doc.height, y + size);
                assert.equal(doc.vertices[doc.vertexIndex(column, row)], base + (inside ? delta : 0));
            }
            assert.deepEqual(doc.validate(), []);
        }
        const slope = new model.Document(12, 12);
        for (let row = 0; row <= slope.height; row++) for (let column = 0; column <= slope.width; column++)
            slope.vertices[slope.vertexIndex(column, row)] = Math.min(4, Math.floor(column / 3));
        const before = slope.snapshot(); slope.adjustArea(2, 2, size, delta);
        for (let row = 2; row <= Math.min(slope.height, 2 + size); row++)
            for (let column = 2; column <= Math.min(slope.width, 2 + size); column++) {
                const index = slope.vertexIndex(column, row);
                assert.equal(slope.vertices[index], Math.max(0, Math.min(4, before.vertices[index] + delta)));
            }
        assert.deepEqual(slope.validate(), []);
    }
    const tiny = new model.Document(1, 1); tiny.adjustArea(0, 0, 8, 1);
    assert.deepEqual(Array.from(tiny.vertices), [1, 1, 1, 1]);
    for (const [base, delta] of [[0, -1], [4, 1]]) {
        const doc = new model.Document(3, 3); doc.vertices.fill(base);
        doc.setNotes('future'); doc.undo(); const before = doc.snapshot();
        assert.equal(doc.adjustArea(0, 0, 8, delta), false);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, 0); assert(doc.canRedo);
        const visited = new Set(); assert.equal(doc.adjustArea(0, 0, 8, 0, visited), false);
        assert.equal(visited.size, 0); assert(doc.canRedo);
    }
});
test('overlapping Raise and Lower brush strokes adjust shared corners once and undo together', () => {
    for (const delta of [-1, 1]) {
        const doc = new model.Document(10, 8), base = 2; doc.vertices.fill(base);
        const before = doc.snapshot(), visited = new Set();
        doc.beginTransaction('Terrain stroke');
        doc.adjustArea(1, 1, 4, delta, visited); doc.adjustArea(3, 2, 4, delta, visited);
        assert.equal(doc.adjustArea(1, 1, 4, delta, visited), false);
        doc.endTransaction();
        for (let row = 0; row <= doc.height; row++) for (let column = 0; column <= doc.width; column++) {
            const first = column >= 1 && column <= 5 && row >= 1 && row <= 5;
            const second = column >= 3 && column <= 7 && row >= 2 && row <= 6;
            assert.equal(doc.vertices[doc.vertexIndex(column, row)], base + (first || second ? delta : 0));
        }
        const after = doc.snapshot(); assert.equal(doc.history.length, 1);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
        doc.beginTransaction('Cancelled terrain'); doc.adjustArea(0, 0, 8, delta); doc.cancelTransaction();
        assert.deepEqual(doc.snapshot(), after);
    }
});
test('invalid or blocked Raise and Lower brushes preserve earlier stroke edits and corner tracking', () => {
    const doc = new model.Document(18, 18); doc.place(4, 3, 3); doc.setNotes('future'); doc.undo();
    const before = doc.snapshot(), visited = new Set(), history = doc.history.length;
    const invalid = [
        ...[-1, 0, 3, 5, 16, 1.5, null, '2', NaN].map(size => [0, 0, size, 1]),
        ...[-2, 2, .5, null, '1', NaN].map(delta => [0, 0, 2, delta]),
        [-1, 0, 2, 1], [18, 0, 2, 1], [0, -1, 2, 1], [0, 18, 2, 1], [0, 0, 2, 1, []]
    ];
    for (const args of invalid) {
        assert.throws(() => doc.adjustArea(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history); assert(doc.canRedo);
    }
    assert.throws(() => doc.adjustArea(2, 2, 4, 1, visited), /bend/);
    assert.equal(visited.size, 0); assert.deepEqual(doc.snapshot(), before); assert(doc.canRedo);
    doc.beginTransaction('Terrain stroke'); doc.adjustArea(12, 12, 2, 1, visited);
    const earlier = doc.snapshot(), selected = [...visited];
    assert.throws(() => doc.adjustArea(2, 2, 4, 1, visited), /bend/);
    assert.deepEqual([...visited], selected); assert.deepEqual(doc.snapshot(), earlier);
    doc.endTransaction(); assert.equal(doc.history.length, history + 1);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
});
test('blocked Level leaves heights and surfaces atomic inside and outside a drag', () => {
    const doc = new model.Document(12, 12);
    doc.place(4, 3, 3); doc.setNotes('future'); doc.undo();
    const before = doc.snapshot(), history = doc.history.length;
    assert.throws(() => doc.level(2, 2, 1, 2), /bend/);
    assert.deepEqual(doc.snapshot(), before);
    assert.equal(doc.history.length, history); assert.equal(doc.canRedo, true);
    doc.beginTransaction('Terrain stroke'); doc.level(8, 8, 1, 1);
    const earlierTile = doc.snapshot();
    assert.throws(() => doc.level(2, 2, 1, 2), /bend/);
    assert.deepEqual(doc.snapshot(), earlierTile);
    doc.endTransaction(); assert.equal(doc.history.length, history + 1);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), earlierTile);
    // Changing the slope beneath an existing native hill road is also atomic.
    const slope = new model.Document(4, 4);
    for (let y = 0; y <= 4; y++) for (let x = 0; x <= 4; x++) slope.vertices[y * 5 + x] = Math.min(x, 2);
    slope.place(5, 1, 1);
    const supported = slope.snapshot();
    assert.throws(() => slope.level(2, 1, 1, 2), /bend/);
    assert.deepEqual(slope.snapshot(), supported);
});
test('Level square brushes flatten their complete footprint at every height and selected material', () => {
    assert.deepEqual(model.LEVEL_BRUSH_SIZES, [1, 2, 4, 8]);
    for (const size of model.LEVEL_BRUSH_SIZES) for (const base of [0, 2, 4])
        for (let height = 0; height <= 4; height++) for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) {
            const doc = new model.Document(14, 14);
            doc.vertices.fill(base);
            const initial = (surface + 1) % model.TERRAIN_SURFACES.length;
            doc.cells = doc.cells.map(() => ({ surface: initial, halfWaterCorner: 0 }));
            doc.paint(3, 3, initial, 1, surface);
            doc.history = [];
            const before = doc.snapshot();
            doc.levelArea(3, 3, size, height, surface);
            for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) {
                const targeted = x >= 3 && x < 3 + size && y >= 3 && y < 3 + size;
                if (targeted) assert.deepEqual(doc.tileHeights(x, y), [height, height, height, height]);
                const corners = [y * 15 + x, y * 15 + x + 1, (y + 1) * 15 + x, (y + 1) * 15 + x + 1];
                const affected = targeted || corners.some(index => doc.vertices[index] !== before.vertices[index]);
                assert.deepEqual(doc.cells[y * doc.width + x], affected ? { surface, halfWaterCorner: 0 } : before.cells[y * doc.width + x]);
            }
            assert.deepEqual(doc.validate(), []);
            assert.equal(doc.history.length, 1);
            const after = doc.snapshot();
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
            assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
        }
});
test('Level brushes clip at every edge and apply on maps smaller than the selected size', () => {
    for (const size of model.LEVEL_BRUSH_SIZES) for (const [x, y] of [[0, 0], [4, 3], [3, 1], [0, 2]])
        for (const height of [0, 2, 4]) {
            const doc = new model.Document(5, 4); doc.vertices.fill(1);
            doc.levelArea(x, y, size, height, 2);
            for (let row = y; row < Math.min(doc.height, y + size); row++)
                for (let column = x; column < Math.min(doc.width, x + size); column++) {
                    assert.deepEqual(doc.tileHeights(column, row), [height, height, height, height]);
                    assert.deepEqual(doc.cells[row * doc.width + column], { surface: 2, halfWaterCorner: 0 });
                }
            assert.deepEqual(doc.validate(), []);
        }
    const tiny = new model.Document(1, 1);
    tiny.levelArea(0, 0, 8, 4, 3);
    assert.deepEqual(Array.from(tiny.vertices), [4, 4, 4, 4]);
    assert.deepEqual(tiny.cells, [{ surface: 3, halfWaterCorner: 0 }]);
});
test('Level mixed-height brushes preserve the chosen plateau through opposite saddle repairs', () => {
    for (const invert of [false, true]) {
        const doc = new model.Document(10, 10);
        doc.raise(1, 1); doc.raise(6, 6); doc.raise(6, 6);
        if (invert) doc.vertices = doc.vertices.map(value => 4 - value);
        const height = invert ? 3 : 1;
        doc.levelArea(2, 2, 4, height, 2);
        for (let y = 2; y < 6; y++) for (let x = 2; x < 6; x++)
            assert.deepEqual(doc.tileHeights(x, y), [height, height, height, height]);
        assert.deepEqual(doc.validate(), []);
    }
    const corner = new model.Document(5, 5);
    for (let y = 0; y <= 5; y++) for (let x = 0; x <= 5; x++)
        corner.vertices[y * 6 + x] = Math.max(0, 2 - Math.max(Math.abs(x - 3), Math.abs(y - 3)));
    corner.vertices[0] = 1;
    assert.deepEqual(corner.validate(), []);
    corner.levelArea(1, 1, 2, 1, 3);
    for (let y = 1; y < 3; y++) for (let x = 1; x < 3; x++)
        assert.deepEqual(corner.tileHeights(x, y), [1, 1, 1, 1]);
    assert.deepEqual(corner.validate(), []);
});
test('Level area validation and blocked structures leave earlier stroke edits atomic', () => {
    const doc = new model.Document(18, 18);
    doc.place(4, 3, 3); doc.setNotes('future'); doc.undo();
    const before = doc.snapshot(), history = doc.history.length;
    const invalid = [
        ...[-1, 0, 3, 5, 16, 1.5, null, '2', NaN].map(size => [0, 0, size, 2, 1]),
        ...[-1, 5, .5, null].map(height => [0, 0, 2, height, 1]),
        ...[-1, 4, .5, null].map(surface => [0, 0, 2, 2, surface]),
        [-1, 0, 2, 2, 1], [18, 0, 2, 2, 1], [0, -1, 2, 2, 1], [0, 18, 2, 2, 1]
    ];
    for (const args of invalid) {
        assert.throws(() => doc.levelArea(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), before);
        assert.equal(doc.history.length, history); assert(doc.canRedo);
    }
    assert.throws(() => doc.levelArea(2, 2, 4, 2, 2), /bend/);
    assert.deepEqual(doc.snapshot(), before); assert(doc.canRedo);
    doc.beginTransaction('Terrain stroke'); doc.levelArea(12, 12, 4, 2, 1);
    const earlier = doc.snapshot();
    for (const args of invalid) {
        assert.throws(() => doc.levelArea(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), earlier); assert(doc.pending);
    }
    assert.throws(() => doc.levelArea(2, 2, 4, 2, 2), /bend/);
    assert.deepEqual(doc.snapshot(), earlier); assert(doc.pending);
    doc.endTransaction(); assert.equal(doc.history.length, history + 1);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), earlier);
});
test('overlapping Level brushes share one undo step and preserve no-op redo', () => {
    const doc = new model.Document(18, 18), before = doc.snapshot();
    doc.beginTransaction('Terrain stroke');
    doc.levelArea(1, 1, 8, 2, 1); doc.levelArea(5, 5, 8, 2, 1);
    doc.endTransaction();
    assert.equal(doc.history.length, 1); assert.deepEqual(doc.validate(), []);
    const after = doc.snapshot();
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
    doc.beginTransaction('Terrain stroke'); doc.levelArea(0, 0, 8, 3, 2); doc.cancelTransaction();
    assert.deepEqual(doc.snapshot(), after);
    const flat = new model.Document(4, 4);
    flat.setNotes('future'); flat.undo(); flat.levelArea(0, 0, 8, 0, 0);
    assert.equal(flat.history.length, 0); assert(flat.canRedo);
});
test('one live terrain stroke is one undo operation and undo restores notes', () => {
    const doc = new model.Document(8, 8), before = doc.snapshot();
    doc.beginTransaction('Terrain stroke'); doc.raise(3, 3); doc.raise(3, 3); doc.paint(3, 3, 1, 2); doc.endTransaction();
    assert.equal(doc.history.length, 1); assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.equal(doc.cells[27].surface, 1);
    doc.setNotes('Hello\nWorld'); doc.undo(); assert.equal(doc.notes, ''); doc.redo(); assert.equal(doc.notes, 'Hello\nWorld');
    doc.undo(); doc.paint(1, 1, 3); assert.equal(doc.canRedo, false);
});
test('failed edits roll back atomically, including cancelled drag strokes', () => {
    const doc = new model.Document(8, 8); doc.place(4, 3, 3); const before = doc.snapshot();
    assert.throws(() => doc.raise(3, 3), /bend/); assert.deepEqual(doc.snapshot(), before);
    doc.beginTransaction(); doc.paint(0, 0, 2); doc.cancelTransaction(); assert.deepEqual(doc.snapshot(), before);
});
const SPARSE_TURN_MODELS = new Set([3, 4, 5, 21, 26]);
const SPARSE_BRANCH_MODELS = new Set([8, 9]);
const SPARSE_TILE_COUNT = 2, SPARSE_TILE_ORIGIN = 1, SPARSE_TEST_MAP_SIZE = 4;
function freeCornerCells(footprint) {
    const cells = [];
    for (let y = 0; y < footprint.height; y++) for (let x = 0; x < footprint.width; x++)
        if (!(footprint.mask & (1 << (y * footprint.width + x)))) cells.push([x, y]);
    return cells;
}
function freeCornerVertex([x, y], origin = SPARSE_TILE_ORIGIN) {
    return [origin + x * SPARSE_TILE_COUNT, origin + y * SPARSE_TILE_COUNT];
}
test('turns, chicanes and large branches share free corners with roads in either placement order', () => {
    const entries = model.catalog.filter(entry => SPARSE_TURN_MODELS.has(entry.physical) || SPARSE_BRANCH_MODELS.has(entry.physical));
    for (const entry of entries) for (let rotation = 0; rotation < 4; rotation++) {
        const footprint = model.rotatedFootprint(entry, rotation), free = freeCornerCells(footprint);
        assert.equal(free.length, SPARSE_BRANCH_MODELS.has(entry.physical) ? 1 : 2, entry.name);
        for (const roadFirst of [false, true]) {
            const doc = new model.Document(SPARSE_TEST_MAP_SIZE, SPARSE_TEST_MAP_SIZE);
            const placeRoads = () => free.forEach(([x, y]) => doc.place(4, SPARSE_TILE_ORIGIN + x, SPARSE_TILE_ORIGIN + y));
            if (roadFirst) placeRoads();
            const object = doc.place(entry.id, SPARSE_TILE_ORIGIN, SPARSE_TILE_ORIGIN, 2, rotation);
            if (!roadFirst) placeRoads();
            for (const [x, y] of model.occupied(object)) assert.throws(() => doc.place(151, x, y), /occupied/);
            assert.deepEqual(doc.validate(), []);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
        }
    }
});
test('both free turn corners support raised and lowered hill corners at every elevation', () => {
    const maximumLevel = 4, entries = model.catalog.filter(entry => SPARSE_TURN_MODELS.has(entry.physical) && entry.legacySurface === 0);
    for (const entry of entries) for (let rotation = 0; rotation < 4; rotation++) {
        const footprint = model.rotatedFootprint(entry, rotation), free = freeCornerCells(footprint);
        for (let base = 0; base <= maximumLevel; base++) for (const delta of [-1, 1]) {
            if (base + delta < 0 || base + delta > maximumLevel) continue;
            const doc = new model.Document(SPARSE_TEST_MAP_SIZE, SPARSE_TEST_MAP_SIZE);
            doc.vertices.fill(base);
            const object = doc.place(entry.id, SPARSE_TILE_ORIGIN, SPARSE_TILE_ORIGIN, 1, rotation);
            const before = doc.snapshot();
            doc.beginTransaction('Hill corners');
            for (const cell of free) doc.raise(...freeCornerVertex(cell), delta);
            doc.endTransaction();
            assert.equal(object.baseHeight, base); assert.equal(object.slopeX, 0); assert.equal(object.slopeY, 0);
            const after = doc.snapshot();
            for (const [x, y] of free) {
                const profile = model.terrainProfile(doc.tileHeights(SPARSE_TILE_ORIGIN + x, SPARSE_TILE_ORIGIN + y));
                assert(profile.terrain >= 11, entry.name + ': free cell is a hill corner');
            }
            assert.deepEqual(doc.validate(), []);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
            assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
            const fresh = new model.Document(SPARSE_TEST_MAP_SIZE, SPARSE_TEST_MAP_SIZE);
            fresh.vertices.set(doc.vertices);
            assert.equal(fresh.place(entry.id, SPARSE_TILE_ORIGIN, SPARSE_TILE_ORIGIN, 1, rotation).baseHeight, base);
            assert.deepEqual(fresh.validate(), []);
            assert.throws(() => doc.raise(SPARSE_TILE_ORIGIN + 1, SPARSE_TILE_ORIGIN + 1, delta), /bend/);
            assert.deepEqual(doc.snapshot(), after, 'a rejected road deformation is atomic');
        }
    }
});
test('loading former turn and branch masks releases only their newly reusable corners', () => {
    const formerTurnMasks = [11, 14, 13, 7], headerSize = 32, objectMaskOffset = 8;
    for (const entry of model.catalog.filter(piece => [3, 8, 9, 21, 26].includes(piece.physical))) {
        for (let rotation = 0; rotation < 4; rotation++) {
            const doc = new model.Document(SPARSE_TEST_MAP_SIZE, SPARSE_TEST_MAP_SIZE);
            const object = doc.place(entry.id, SPARSE_TILE_ORIGIN, SPARSE_TILE_ORIGIN, 0, rotation);
            const bytes = model.encodeCstrk(doc), offset = headerSize + doc.vertices.length + 2 * doc.cells.length + objectMaskOffset;
            const former = SPARSE_BRANCH_MODELS.has(entry.physical) ? 15 : formerTurnMasks[entry.rotation];
            bytes[offset] = model.rotatedFootprint({ ...entry, mask: former }, rotation).mask;
            const loaded = model.decodeCstrk(bytes);
            assert.deepEqual(loaded.snapshot(), doc.snapshot());
            for (const [x, y] of freeCornerCells(object)) loaded.place(4, object.x + x, object.y + y);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(loaded)).snapshot(), loaded.snapshot());
            const invalid = bytes.slice(); invalid[offset] = 1;
            assert.throws(() => model.decodeCstrk(invalid), /footprint/);
        }
    }
});
test('large elements accept continuous straight support and reject a change of grade', () => {
    const doc = new model.Document(8, 8);
    doc.vertices.fill(2);
    const object = doc.place(11, 0, 2, 2); assert.equal(object.baseHeight, 2);
    assert.equal(object.slopeX, 0); assert.equal(object.slopeY, 0);
    assert.deepEqual(doc.validate(), []);
    doc.objects = [];
    for (let y = 0; y <= 8; y++) for (let x = 0; x <= 8; x++) doc.vertices[y * 9 + x] = Math.min(x, 4);
    const inclined = doc.place(11, 0, 2, 2);
    assert.equal(inclined.baseHeight, 0); assert.equal(inclined.slopeX, 1); assert.equal(inclined.slopeY, 0);
    doc.objects = [];
    assert.throws(() => doc.place(11, 3, 4), SLOPE_PLACEMENT_ERROR);
});
test('unsupported diagonal planes and saddles are rejected when opening tracks', () => {
    const doc = new model.Document(2, 2);
    const encoded = model.encodeCstrk(doc), headerSize = 32;
    for (let y = 0; y <= 2; y++) for (let x = 0; x <= 2; x++) doc.vertices[y * 3 + x] = x + y;
    assert.throws(() => doc.place(4, 0, 0), SLOPE_PLACEMENT_ERROR);
    assert.throws(() => model.encodeCstrk(doc), /original/);
    encoded.set(doc.vertices, headerSize);
    assert.throws(() => model.decodeCstrk(encoded), /original/);
    doc.vertices.fill(0); doc.vertices[1] = doc.vertices[3] = 1;
    assert.throws(() => model.encodeCstrk(doc), /original/);
});
test('tunnels and slaloms preserve aligned consecutive slopes through undo and save/load', () => {
    for (const id of [66, 67, 115, 116]) {
        const entry = model.catalog.find(piece => piece.id === id);
        for (const surface of [0, 1, 2]) for (let rotation = 0; rotation < 4; rotation++) {
            const direction = (entry.rotation + rotation) % 4;
            const doc = new model.Document(4, 4);
            for (let y = 0; y <= 4; y++) for (let x = 0; x <= 4; x++)
                doc.vertices[y * 5 + x] = direction % 2 ? x : y;
            const before = doc.snapshot();
            const object = doc.place(id, 1, 1, surface, rotation), placed = doc.snapshot();
            assert.equal(object.baseHeight, 1);
            assert.equal(object.slopeX, direction % 2 ? 1 : 0);
            assert.equal(object.slopeY, direction % 2 ? 0 : 1);
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
            assert(doc.redo()); assert.deepEqual(doc.snapshot(), placed);
            const encoded = model.encodeCstrk(doc), record = 32 + doc.vertices.length + 2 * doc.cells.length;
            assert.equal(new DataView(encoded.buffer).getUint16(record, true), id, 'store the original stunt ID');
            assert.deepEqual(model.decodeCstrk(encoded).snapshot(), placed);
            assert.throws(() => doc.raise(1, 1), /bend/);
            assert.deepEqual(doc.snapshot(), placed, 'rejected terrain changes preserve the stunt');
            const second = direction % 2 ? [2, 1] : [1, 2];
            doc.place(id, ...second, surface, rotation);
            assert.deepEqual(doc.validate(), []);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
        }
        const flat = new model.Document(4, 4);
        for (let level = 0; level <= 4; level++) {
            flat.vertices.fill(level); assert.doesNotThrow(() => flat.place(id, 0, 1)); flat.objects = [];
        }
    }
});
test('sloped stunts require v5 while valid v3 and v4 tracks upgrade before new placements', () => {
    for (const id of [66, 67, 115, 116]) {
        const entry = model.catalog.find(piece => piece.id === id);
        const source = new model.Document(4, 4);
        for (let y = 0; y <= 4; y++) for (let x = 0; x <= 4; x++)
            source.vertices[y * 5 + x] = entry.rotation % 2 ? Math.min(x, 2) : Math.min(y, 2);
        const placed = source.place(id, 1, 1);
        const encoded = model.encodeCstrk(source);
        for (const version of [3, 4]) {
            const invalid = encoded.slice(); new DataView(invalid.buffer).setUint16(8, version, true);
            assert.throws(() => model.decodeCstrk(invalid), /require.*version v5/);
            source.version = version;
            source.objects = [placed];
            assert.throws(() => model.encodeCstrk(source), /require.*version v5/);
            source.objects = [];
            assert.throws(() => source.place(id, 1, 1), /require.*version v5/);
            const legacy = model.encodeCstrk(source), upgraded = model.decodeCstrk(legacy);
            assert.equal(upgraded.version, model.VERSION);
            upgraded.place(id, 1, 1);
            assert.deepEqual(model.decodeCstrk(model.encodeCstrk(upgraded)).snapshot(), upgraded.snapshot());
        }
        for (const version of [3, 4]) {
            const flat = new model.Document(4, 4); flat.version = version; flat.place(id, 1, 1);
            assert.equal(model.decodeCstrk(model.encodeCstrk(flat)).objects[0].id, id);
        }
    }
});
test('expanded road surfaces are available across road and stunt families', () => {
    for (const id of [40, 49, 53, 60, 64, 66, 68, 70, 75, 83, 85, 87, 99, 105, 109, 115, 117, 121]) {
        for (const surface of [0, 1, 2]) assert.doesNotThrow(() => new model.Document(4, 4).place(id, 0, 0, surface));
    }
});
test('all loop and pipe variations preserve dirt and ice through placement, validation and reload', () => {
    const loopAndPipeModels = new Set([27, 29, 30, 31]);
    const entries = model.catalog.filter(piece => loopAndPipeModels.has(piece.physical));
    assert.deepEqual(new Set(entries.map(piece => piece.physical)), loopAndPipeModels);
    for (const entry of entries) {
        assert.deepEqual(entry.surfaces, [0, 1, 2]);
        for (const surface of [1, 2]) for (let rotation = 0; rotation < 4; rotation++) for (const level of [0, 4]) {
            const doc = new model.Document(4, 4);
            doc.vertices.fill(level);
            doc.place(entry.id, 1, 1, surface, rotation);
            assert.deepEqual(doc.validate(), []);
            const loaded = model.decodeCstrk(model.encodeCstrk(doc));
            assert.equal(loaded.objects[0].surface, surface);
            assert.deepEqual(loaded.snapshot(), doc.snapshot());
        }
    }
});
test('overpass palette variants keep the lower road independent through rotations, history and reload', () => {
    const variants = model.library.filter(piece => piece.physical === model.OVERPASS_PHYSICAL_MODEL);
    assert.deepEqual(variants.map(piece => piece.name), ['Overpass over asphalt', 'Overpass over dirt', 'Overpass over ice']);
    assert.deepEqual(variants.map(piece => piece.lowerSurface), [0, 1, 2]);
    assert.equal(new Set(variants.map(piece => piece.key)).size, variants.length);
    for (const selected of variants) for (const surface of [0, 1, 2]) for (let direction = 0; direction < 4; direction++) {
        const doc = new model.Document(4, 4), variant = model.pieceVariant(selected, direction);
        assert.equal(variant.piece.key, selected.key);
        assert.equal(variant.piece.lowerSurface, selected.lowerSurface);
        assert.equal(variant.piece.name, selected.name);
        const placed = doc.place(variant.piece.id, 1, 1, surface, variant.rotation, selected.lowerSurface);
        assert.equal(placed.surface, surface); assert.equal(placed.lowerSurface, selected.lowerSurface);
        const expected = doc.snapshot();
        assert(doc.undo()); assert.equal(doc.objects.length, 0);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), expected);
        const encoded = model.encodeCstrk(doc), objectOffset = 32 + doc.vertices.length + doc.cells.length * 2;
        assert.equal(encoded[objectOffset + 12], selected.lowerSurface);
        assert.deepEqual(Array.from(encoded.subarray(objectOffset + 13, objectOffset + 16)), [0, 0, 0]);
        assert.deepEqual(model.decodeCstrk(encoded).snapshot(), expected);
    }
    assert.throws(() => new model.Document(4, 4).place(4, 1, 1, 0, 0, 1), /Only overpasses/);
    for (const lowerSurface of [-1, 3, 1.5])
        assert.throws(() => new model.Document(4, 4).place(101, 1, 1, 0, 0, lowerSurface), /lower road surface/);
});
test('tunnel with slalom remains distinct through direction, placement, history and reload', () => {
    const selected = model.library.find(piece => piece.tunnelSlalom);
    const ordinary = model.library.find(piece => piece.physical === model.SLALOM_PHYSICAL_MODEL && !piece.tunnelSlalom);
    assert(selected && ordinary);
    assert.equal(selected.name, 'Tunnel with slalom'); assert.equal(selected.group, 4);
    assert.notEqual(selected.key, ordinary.key);
    for (const direction of [0, 1, 2, 3]) for (const surface of model.SURFACES.keys()) for (const level of [0, 4]) {
        const variant = model.pieceVariant(selected, direction);
        const display = model.pieceDisplayVariant(variant.piece, variant.rotation);
        assert.equal(variant.piece.tunnelSlalom, 1); assert.equal(display.piece.tunnelSlalom, 1);
        assert.equal(display.piece.name, selected.name);
        assert.equal(model.pieceVariant(ordinary, direction).piece.tunnelSlalom, undefined);
        const doc = new model.Document(4, 4); doc.vertices.fill(level);
        const before = doc.snapshot();
        const object = doc.place(variant.piece.id, 1, 1, surface, variant.rotation, 0, variant.piece.tunnelSlalom);
        assert.equal(object.tunnelSlalom, 1); assert.equal(object.surface, surface);
        const placed = doc.snapshot(), bytes = model.encodeCstrk(doc);
        const record = 32 + doc.vertices.length + doc.cells.length * 2;
        assert.equal(bytes[record + 13], 1);
        assert.deepEqual(Array.from(bytes.subarray(record + 14, record + 16)), [0, 0]);
        assert.deepEqual(model.decodeCstrk(bytes).snapshot(), placed);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), placed);
    }
});
test('tunnel with slalom flags require v7 and only apply to slalom objects', () => {
    const doc = new model.Document(4, 4); doc.place(115, 1, 1, 0, 0, 0, 1);
    const bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
    for (const version of [3, 4, 5, 6]) {
        doc.version = version;
        assert.throws(() => model.encodeCstrk(doc), /version v7/);
        assert.throws(() => doc.placement(115, 2, 2, 0, 0, 0, 1), /version v7/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(8, version, true);
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    doc.version = model.VERSION;
    for (const id of [4, 66, 101, 151]) {
        assert.throws(() => doc.placement(id, 2, 2, 0, 0, 0, 1), /only slalom/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(record, id, true);
        assert.throws(() => model.decodeCstrk(invalid), /only slalom/);
    }
    for (const flag of [-1, 2, 1.5, true]) assert.throws(() => doc.placement(115, 2, 2, 0, 0, 0, flag), /flag/);
    for (const offset of [13, 14, 15]) {
        const invalid = bytes.slice(); invalid[record + offset] = 2;
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    doc.objects[0].tunnelSlalom = 2;
    assert.throws(() => model.encodeCstrk(doc), /flag/);
});
test('pine groups preserve counts through directions, sloped placement, clipboard and reload', () => {
    const groups = model.library.filter(piece => piece.pineCount);
    assert.deepEqual(groups.map(piece => [piece.name, piece.pineCount, piece.group]),
        [['Pine trees (10)', 10, 10], ['Pine trees (6)', 6, 10]]);
    const ordinary = model.library.find(piece => piece.physical === model.PINE_PHYSICAL_MODEL && !piece.pineCount);
    assert(ordinary); assert.equal(ordinary.name, 'Pine tree');
    for (const selected of groups) for (const direction of [0, 1, 2, 3]) {
        const variant = model.pieceVariant(selected, direction), display = model.pieceDisplayVariant(variant.piece, variant.rotation);
        assert.equal(variant.piece.pineCount, selected.pineCount); assert.equal(display.piece.pineCount, selected.pineCount);
        assert.equal(display.piece.key, selected.key); assert.equal(display.piece.name, selected.name);
        assert.equal((display.piece.rotation + display.rotation) % 4, direction);
        assert.equal(model.pieceVariant(ordinary, direction).piece.pineCount, undefined);
        for (const [slopeX, slopeY] of [[0, 0], ...SLOPE_DIRECTIONS]) {
            const doc = slopeX || slopeY ? slopeDocument(selected, slopeX, slopeY) : new model.Document(4, 4);
            const before = doc.snapshot();
            const object = doc.place(variant.piece.id, 1, 1, 2, variant.rotation, 0, 0, 0, selected.pineCount);
            assert.equal(object.pineCount, selected.pineCount); assert.equal(object.surface, 0);
            assert.equal(object.slopeX, slopeX); assert.equal(object.slopeY, slopeY);
            assert.deepEqual([object.width, object.height, object.mask], [1, 1, 1]);
            const placed = doc.snapshot(), bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
            assert.equal(bytes[record + 15], selected.pineCount);
            assert.deepEqual(model.decodeCstrk(bytes).snapshot(), placed);
            const clipboard = doc.copyRegion({ x: 1, y: 1, width: 1, height: 1 });
            for (const transformed of [clipboard, model.flipClipboard(clipboard, 'horizontal'), model.flipClipboard(clipboard, 'vertical'), model.rotateClipboard(clipboard, 1)]) {
                assert.equal(transformed.objects[0].pineCount, selected.pineCount);
                const target = new model.Document(4, 4);
                target.pasteRegion(transformed, 2, 2);
                assert.equal(target.objects[0].pineCount, selected.pineCount);
                assert.deepEqual(model.decodeCstrk(model.encodeCstrk(target)).snapshot(), target.snapshot());
            }
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
            assert(doc.redo()); assert.deepEqual(doc.snapshot(), placed);
        }
    }
});
test('pine brushes preview and place exactly one selected group per tile with atomic undo and reload', () => {
    assert.deepEqual(model.PINE_BRUSH_SIZES, [1, 2, 4, 8]);
    assert(Object.isFrozen(model.PINE_BRUSH_SIZES));
    for (const count of [6, 10]) for (const size of model.PINE_BRUSH_SIZES) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(10, 10); doc.vertices.fill(2);
        doc.setNotes('Keep the terrain and notes');
        const before = doc.snapshot(), history = doc.history.length;
        const preview = doc.pineBrushPreview(1, 1, size, count, rotation);
        assert.equal(preview.length, size * size);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
        for (const object of preview) {
            assert.equal(object.id, 153); assert.equal(object.pineCount, count);
            assert.equal(object.rotation, rotation); assert.equal(object.surface, 0);
            assert.equal(object.width, 1); assert.equal(object.height, 1); assert.equal(object.mask, 1);
            assert.equal(object.baseHeight, 2); assert.equal(object.slopeX, 0); assert.equal(object.slopeY, 0);
        }
        const placed = doc.placePineBrush(1, 1, size, count, rotation);
        assert.deepEqual(placed, preview);
        assert.equal(doc.history.length, history + 1);
        assert.deepEqual(doc.vertices, Uint8Array.from(before.vertices)); assert.deepEqual(doc.cells, before.cells);
        assert.equal(doc.notes, before.notes); assert.equal(doc.version, before.version);
        const after = doc.snapshot();
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
        preview[0].pineCount = 0;
        assert.equal(doc.objects[0].pineCount, count, 'preview objects must be detached from placed records');
    }
});
test('pine brushes clip at rectangular map edges and support maps smaller than the brush', () => {
    for (const size of model.PINE_BRUSH_SIZES) for (const [x, y] of [[0, 0], [7, 6], [5, 3]]) {
        const doc = new model.Document(8, 7);
        const placed = doc.placePineBrush(x, y, size, 6);
        assert.equal(placed.length, Math.min(size, doc.width - x) * Math.min(size, doc.height - y));
        assert.deepEqual(new Set(placed.map(object => object.x + ':' + object.y)).size, placed.length);
        assert(placed.every(object => object.x >= x && object.x < doc.width && object.y >= y && object.y < doc.height));
        assert.deepEqual(doc.validate(), []);
    }
    const tiny = new model.Document(1, 1);
    assert.equal(tiny.placePineBrush(0, 0, 8, 10).length, 1);
});
test('pine brush groups retain each tile support plane over positive and negative straight slopes', () => {
    for (const count of [6, 10]) for (const axis of [0, 1]) for (const sign of [-1, 1]) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(8, 8), stride = doc.width + 1;
        for (let y = 0; y <= doc.height; y++) for (let x = 0; x <= doc.width; x++) {
            const rise = Math.max(0, Math.min(4, (axis ? y : x) - 2));
            doc.vertices[y * stride + x] = sign > 0 ? rise : 4 - rise;
        }
        const before = doc.snapshot(), preview = doc.pineBrushPreview(2, 2, 4, count, rotation);
        assert.equal(preview.length, 16); assert.deepEqual(doc.snapshot(), before);
        for (const object of preview) {
            const heights = doc.tileHeights(object.x, object.y);
            assert.equal(object.baseHeight, heights[0]);
            assert.equal(object.slopeX, axis ? 0 : sign); assert.equal(object.slopeY, axis ? sign : 0);
            assert.equal(object.rotation, rotation); assert.equal(object.pineCount, count);
        }
        assert.deepEqual(doc.placePineBrush(2, 2, 4, count, rotation), preview);
        assert.deepEqual(doc.validate(), []);
    }
});
test('pine brushes skip occupied tiles and hill corners while using free multi-tile footprint cells', () => {
    const doc = new model.Document(10, 10);
    doc.raise(4, 4); const road = doc.place(4, 2, 2);
    const before = doc.snapshot(), preview = doc.pineBrushPreview(2, 2, 4, 10, 1);
    assert.equal(preview.length, 11, 'skip one road and the four valid hill corners');
    for (const object of preview) {
        assert(!(object.x === road.x && object.y === road.y));
        assert(model.terrainProfile(doc.tileHeights(object.x, object.y)).terrain <= 10);
    }
    assert.deepEqual(doc.placePineBrush(2, 2, 4, 10, 1), preview);
    assert.deepEqual(doc.objects[0], before.objects[0]);
    assert.deepEqual(doc.vertices, Uint8Array.from(before.vertices)); assert.deepEqual(doc.cells, before.cells);
    assert.deepEqual(doc.validate(), []);
    const corners = new model.Document(4, 4), turn = corners.place(11, 1, 1);
    const occupied = new Set(model.occupied(turn).map(cell => cell.join(':')));
    const trees = corners.placePineBrush(1, 1, 2, 6);
    assert.equal(trees.length, 2);
    assert(trees.every(object => !occupied.has(object.x + ':' + object.y)));
    assert.deepEqual(corners.validate(), []);
});
test('pine brush input validation and malformed terrain failures never partially place a stroke', () => {
    const doc = new model.Document(8, 8);
    const invalid = [[0, 0, 0, 6], [0, 0, 3, 6], [0, 0, '2', 6], [0, 0, 2, 0], [0, 0, 2, 5],
        [0, 0, 2, '6'], [0, 0, 2, 6, -1], [0, 0, 2, 6, 4], [-1, 0, 2, 6], [0, 8, 2, 6]];
    const before = doc.snapshot();
    for (const args of invalid) {
        assert.throws(() => doc.pineBrushPreview(...args), /Invalid/);
        assert.throws(() => doc.placePineBrush(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, 0);
    }
    doc.placePineBrush(0, 0, 8, 6);
    doc.version = model.PINE_GROUP_VERSION - 1;
    assert.throws(() => doc.pineBrushPreview(0, 0, 8, 10), /version v9/);
    assert.throws(() => doc.placePineBrush(0, 0, 8, 10), /version v9/);
    doc.version = model.VERSION; doc.objects = []; doc.history = [];
    doc.beginTransaction('Tree stroke'); doc.placePineBrush(0, 0, 1, 6);
    doc.vertices[3 * (doc.width + 1) + 3] = 4;
    const earlierStroke = doc.snapshot(), pending = doc.pending;
    assert.throws(() => doc.placePineBrush(2, 2, 4, 10), /invalid terrain/);
    assert.deepEqual(doc.snapshot(), earlierStroke); assert.equal(doc.pending, pending);
    assert.equal(doc.history.length, 0);
    doc.cancelTransaction(); assert.deepEqual(doc.snapshot(), before);
});
test('overlapping pine brushes join drag history and repeated occupied strokes preserve redo', () => {
    const doc = new model.Document(10, 10), before = doc.snapshot();
    doc.beginTransaction('Tree stroke');
    doc.placePineBrush(1, 1, 2, 6); doc.placePineBrush(2, 2, 4, 10, 3);
    const after = doc.snapshot();
    assert.equal(doc.objects.length, 19);
    assert.equal(doc.objects.filter(object => object.pineCount === 6).length, 4);
    assert.equal(doc.placePineBrush(1, 1, 2, 10).length, 0, 'leave existing groups unchanged');
    doc.endTransaction(); assert.equal(doc.history.length, 1);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
    doc.setNotes('Future'); doc.undo();
    const history = doc.history.length, future = doc.future.length;
    assert.equal(doc.placePineBrush(1, 1, 2, 10).length, 0);
    assert.equal(doc.history.length, history); assert.equal(doc.future.length, future);
    doc.beginTransaction('Cancelled forest'); doc.placePineBrush(7, 7, 2, 6);
    doc.cancelTransaction(); assert.deepEqual(doc.snapshot(), after);
});
const CROP_FIELD_CASES = [
    [model.WHEAT_FIELD_ID, 'Wheat field', model.WHEAT_FIELD_VERSION],
    [model.TULIP_FIELD_ID, 'Tulip field', model.TULIP_FIELD_VERSION],
    [model.VINE_FIELD_ID, 'Vine field', model.VINE_FIELD_VERSION]
];
test('crop fields are distinct scenery and round-trip on flat ground and every straight slope', () => {
    assert(!model.isCropField(153)); assert(!model.isCropField(model.VINE_FIELD_ID + 1));
    for (const [id, name] of CROP_FIELD_CASES) {
        const entry = model.library.find(piece => piece.id === id);
        assert(entry); assert.equal(entry.name, name); assert(entry.decoration); assert.equal(entry.group, 10);
        assert(model.isCropField(id));
        for (let rotation = 0; rotation < 4; rotation++) for (const [slopeX, slopeY] of [[0, 0], ...SLOPE_DIRECTIONS]) {
            const doc = new model.Document(1, 1);
            doc.vertices.set([2, 2 + slopeX, 2 + slopeY, 2 + slopeX + slopeY]);
            const before = doc.snapshot(), object = doc.place(entry.id, 0, 0, 2, rotation);
            assert.equal(object.surface, 0); assert.equal(object.slopeX, slopeX); assert.equal(object.slopeY, slopeY);
            assert.deepEqual(doc.validate(), []);
            const bytes = model.encodeCstrk(doc), reopened = model.decodeCstrk(bytes);
            assert.deepEqual(reopened.snapshot(), doc.snapshot());
            assert.deepEqual(model.encodeCstrk(reopened), bytes);
            const clip = doc.copyRegion({ x: 0, y: 0, width: 1, height: 1 });
            assert.deepEqual(model.rotateClipboard(clip, 4), clip);
            for (const axis of ['horizontal', 'vertical']) assert.deepEqual(model.flipClipboard(model.flipClipboard(clip, axis), axis), clip);
            const pasted = new model.Document(1, 1); pasted.vertices.set(doc.vertices);
            pasted.pasteRegion(clip, 0, 0); assert.deepEqual(pasted.objects, doc.objects);
            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before); assert(doc.redo());
        }
    }
});
test('crop fields enforce their introduction revisions and reject unrelated flags or footprints', () => {
    for (const [id, , requiredVersion] of CROP_FIELD_CASES) {
        const doc = new model.Document(2, 2);
        doc.place(id, 0, 0);
        const bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
        const versionError = new RegExp('field.*version v' + requiredVersion, 'i');
        for (let version = 3; version < requiredVersion; version++) {
            doc.version = version;
            const before = doc.snapshot(), history = doc.history.length;
            assert.throws(() => model.encodeCstrk(doc), versionError);
            assert.throws(() => doc.place(id, 1, 1), versionError);
            assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
            const older = bytes.slice(); new DataView(older.buffer).setUint16(8, version, true);
            assert.throws(() => model.decodeCstrk(older), versionError);
        }
        doc.version = requiredVersion;
        const minimum = model.encodeCstrk(doc), upgraded = model.decodeCstrk(minimum);
        assert.equal(upgraded.version, model.VERSION); assert.deepEqual(upgraded.objects, doc.objects);
        upgraded.version = requiredVersion;
        assert.deepEqual(model.encodeCstrk(upgraded), minimum);
        for (const [offset, value] of [[6, 2], [7, 2], [8, 0], [12, 1], [13, 1], [14, 1], [15, 6]]) {
            const corrupt = bytes.slice(); corrupt[record + offset] = value;
            assert.throws(() => model.decodeCstrk(corrupt));
        }
        const future = bytes.slice(); new DataView(future.buffer).setUint16(8, 101, true);
        assert.equal(model.decodeCstrk(future).version, 101);
    }
});
test('pine groups require v9 and reject other counts and backing elements atomically', () => {
    const doc = new model.Document(4, 4); doc.place(153, 1, 1, 0, 0, 0, 0, 0, 10);
    const bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
    for (let version = 3; version < model.PINE_GROUP_VERSION; version++) {
        doc.version = version;
        assert.throws(() => model.encodeCstrk(doc), /version v9/);
        assert.throws(() => doc.placement(153, 2, 2, 0, 0, 0, 0, 0, 5), /version v9/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(8, version, true);
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    doc.version = model.VERSION;
    for (const id of [4, 85, 115, 151, 152, 154]) {
        assert.throws(() => doc.placement(id, 2, 2, 0, 0, 0, 0, 0, 5), /only pine trees/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(record, id, true);
        assert.throws(() => model.decodeCstrk(invalid), /only pine trees/);
    }
    const before = doc.snapshot(), history = doc.history.length;
    for (const count of [-1, 1, 4, 7, 11, 255, 1.5, true]) {
        assert.throws(() => doc.place(153, 2, 2, 0, 0, 0, 0, 0, count), /pine tree count/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
        if (Number.isInteger(count) && count > 0) {
            const invalid = bytes.slice(); invalid[record + 15] = count;
            assert.throws(() => model.decodeCstrk(invalid), /element flags/);
        }
    }
    for (const count of [6, 10]) {
        const invalid = bytes.slice(); invalid[record + 13] = 1; invalid[record + 15] = count;
        assert.throws(() => model.decodeCstrk(invalid), /only slalom/);
    }
    doc.objects[0].pineCount = 2;
    assert.throws(() => model.encodeCstrk(doc), /pine tree count/);
});
test('six-tree groups require v10 and imported count five becomes six before editing or saving', () => {
    const doc = new model.Document(4, 4);
    doc.place(153, 1, 1, 0, 3, 0, 0, 0, 6);
    const bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
    assert.equal(bytes[record + 15], 6);
    assert.equal(new DataView(bytes.buffer).getUint16(8, true), model.VERSION);
    doc.version = model.PINE_SIX_VERSION - 1;
    const before = doc.snapshot(), history = doc.history.length;
    assert.throws(() => model.encodeCstrk(doc), /version v10/);
    assert.throws(() => doc.place(153, 2, 2, 0, 0, 0, 0, 0, 6), /version v10/);
    assert.throws(() => doc.pineBrushPreview(0, 0, 2, 6), /version v10/);
    assert.throws(() => doc.placePineBrush(0, 0, 2, 6), /version v10/);
    assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
    new DataView(bytes.buffer).setUint16(8, model.PINE_SIX_VERSION - 1, true);
    assert.throws(() => model.decodeCstrk(bytes), /element flags/);

    for (const version of [model.PINE_GROUP_VERSION, model.PINE_SIX_VERSION, 101]) {
        const encoded = bytes.slice(); encoded[record + 15] = 5;
        new DataView(encoded.buffer).setUint16(8, version, true);
        const reopened = model.decodeCstrk(encoded);
        assert.equal(reopened.version, Math.max(version, model.VERSION));
        assert.equal(reopened.objects[0].pineCount, 6);
        assert.equal(reopened.objects[0].rotation, 3);
        assert.deepEqual(reopened.validate(), []);
        const saved = model.encodeCstrk(reopened);
        assert.equal(saved[record + 15], 6);
        assert.equal(new DataView(saved.buffer).getUint16(8, true), reopened.version);
        assert.deepEqual(model.decodeCstrk(saved).snapshot(), reopened.snapshot());
        const clipboard = reopened.copyRegion({ x: 1, y: 1, width: 1, height: 1 });
        assert.equal(clipboard.objects[0].pineCount, 6);
        const importedClipboard = { ...clipboard, objects: clipboard.objects.map(object => ({ ...object, pineCount: 5 })) };
        for (const contents of [clipboard, importedClipboard, model.rotateClipboard(importedClipboard, 1), model.flipClipboard(importedClipboard, 'horizontal')]) {
            const target = new model.Document(4, 4); target.pasteRegion(contents, 2, 2);
            assert.equal(target.objects[0].pineCount, 6);
            assert.equal(model.decodeCstrk(model.encodeCstrk(target)).objects[0].pineCount, 6);
            assert.equal(target.placePineBrush(0, 0, 1, target.objects[0].pineCount).length, 1);
        }
    }
    for (let version = 3; version < model.PINE_GROUP_VERSION; version++) {
        const invalid = bytes.slice(); invalid[record + 15] = 5;
        new DataView(invalid.buffer).setUint16(8, version, true);
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    const malformed = bytes.slice(); malformed[record + 15] = 5; malformed[record + 12] = 1;
    assert.throws(() => model.decodeCstrk(malformed), /Only overpasses/);
    const current = new model.Document(4, 4);
    assert.equal(current.place(153, 1, 1, 0, 0, 0, 0, 0, 5).pineCount, 6);
    assert(!model.library.some(piece => piece.pineCount === 5));
});
test('barrel roll ramps retain all launch directions, footprints and history after reload', () => {
    const selected = model.library.find(piece => piece.rollRamp);
    const ordinary = model.library.find(piece => piece.physical === model.ROLL_RAMP_PHYSICAL_MODEL && !piece.rollRamp);
    assert(selected && ordinary);
    assert.equal(selected.name, 'Barrel roll ramp'); assert.equal(selected.group, 4);
    assert.notEqual(selected.key, ordinary.key);
    for (const direction of [0, 1, 2, 3]) for (const surface of model.SURFACES.keys()) for (const level of [0, 4]) {
        const variant = model.pieceVariant(selected, direction);
        const display = model.pieceDisplayVariant(variant.piece, variant.rotation);
        assert.equal(variant.piece.rollRamp, 1); assert.equal(display.piece.rollRamp, 1);
        assert.equal((display.piece.rotation + display.rotation) % 4, (direction + 2) % 4);
        assert.equal(display.piece.name, selected.name);
        assert.equal(model.pieceVariant(ordinary, direction).piece.rollRamp, undefined);
        const doc = new model.Document(4, 4); doc.vertices.fill(level);
        const before = doc.snapshot();
        const object = doc.place(variant.piece.id, 1, 1, surface, variant.rotation, 0, 0, variant.piece.rollRamp);
        assert.equal(object.rollRamp, 1); assert.equal(object.surface, surface);
        assert.equal(object.width, direction % 2 ? 2 : 1);
        assert.equal(object.height, direction % 2 ? 1 : 2);
        assert.equal(object.mask, 3);
        const placed = doc.snapshot(), bytes = model.encodeCstrk(doc);
        const record = 32 + doc.vertices.length + doc.cells.length * 2;
        assert.equal(bytes[record + 14], 1); assert.equal(bytes[record + 15], 0);
        assert.deepEqual(model.decodeCstrk(bytes).snapshot(), placed);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), placed);
    }
});
test('barrel roll ramps require v8 and reject invalid variants without editing the document', () => {
    const doc = new model.Document(4, 4); doc.place(85, 1, 1, 0, 0, 0, 0, 1);
    const bytes = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
    for (let version = 3; version < model.ROLL_RAMP_VERSION; version++) {
        doc.version = version;
        assert.throws(() => model.encodeCstrk(doc), /version v8/);
        assert.throws(() => doc.placement(85, 0, 0, 0, 0, 0, 0, 1), /version v8/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(8, version, true);
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    doc.version = model.VERSION;
    for (const id of [4, 64, 66, 101, 115, 151]) {
        assert.throws(() => doc.placement(id, 0, 0, 0, 0, 0, 0, 1), /only horizontal corkscrew/);
        const invalid = bytes.slice(); new DataView(invalid.buffer).setUint16(record, id, true);
        assert.throws(() => model.decodeCstrk(invalid), /only horizontal corkscrew/);
    }
    const before = doc.snapshot(), history = doc.history.length;
    for (const flag of [-1, 2, 1.5, true]) {
        assert.throws(() => doc.place(85, 0, 0, 0, 0, 0, 0, flag), /flag/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
    }
    for (const offset of [14, 15]) {
        const invalid = bytes.slice(); invalid[record + offset] = 2;
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    const both = bytes.slice(); both[record + 13] = 1;
    assert.throws(() => model.decodeCstrk(both), /only slalom/);
    doc.objects[0].rollRamp = 2;
    assert.throws(() => model.encodeCstrk(doc), /flag/);
});
test('pine group artwork keeps each logical count, varied sizes and transparent gaps', () => {
    const nativeSize = 16, green = 10, trunk = 6;
    const pine = { width: nativeSize, height: nativeSize, pixels: new Uint8Array(nativeSize * nativeSize),
        mask: { width: nativeSize, height: nativeSize, pixels: new Uint8Array(nativeSize * nativeSize).fill(15) } };
    for (let y = 0; y < 12; y++) for (let x = 7 - Math.floor(y / 3); x <= 7 + Math.floor(y / 3); x++)
        pine.pixels[y * nativeSize + x + 1] = green;
    for (let y = 12; y < 14; y++) for (let x = 6; x <= 8; x++) pine.pixels[y * nativeSize + x + 1] = trunk;
    const icons = new Map([[153, pine]]);
    for (const count of [6, 10]) {
        const layout = resources.pineTreeLayout(count);
        assert.equal(layout.length, count, 'each group contains its selected number of trees');
        assert(new Set(layout.map(tree => tree[2])).size > 1, 'the individual trees have different scales');
        const neighbor = resources.pineTreeLayout(count, 1, 0);
        assert.notDeepEqual(layout.map(tree => tree.slice(0, 2)), neighbor.map(tree => tree.slice(0, 2)), 'neighboring tiles vary tree positions');
        assert.notDeepEqual(layout.map(tree => tree[2]), neighbor.map(tree => tree[2]), 'neighboring tiles vary tree sizes');
        const bitmap = resources.composePieceTileBitmap(icons, 153, 0, 0, count);
        assert.deepEqual(bitmap, resources.composePieceTileBitmap(icons, 153, 0, 0, count));
        assert.equal(bitmap.width, bitmap.height);
        const seen = new Set(), trees = [];
        for (let index = 0; index < bitmap.alpha.length; index++) {
            if (!bitmap.alpha[index] || seen.has(index)) continue;
            const queue = [index]; seen.add(index);
            for (let cursor = 0; cursor < queue.length; cursor++) {
                const current = queue[cursor];
                for (const step of [-1, 1, -bitmap.width, bitmap.width]) {
                    const next = current + step;
                    if (next < 0 || next >= bitmap.alpha.length || Math.abs(next % bitmap.width - current % bitmap.width) > 1 ||
                        !bitmap.alpha[next] || seen.has(next)) continue;
                    seen.add(next); queue.push(next);
                }
            }
            const xs = queue.map(pixel => pixel % bitmap.width), ys = queue.map(pixel => Math.floor(pixel / bitmap.width));
            trees.push({ x: Math.min(...xs), y: Math.min(...ys), height: Math.max(...ys) - Math.min(...ys) + 1 });
            assert(queue.some(pixel => bitmap.pixels[pixel] === trunk), 'every tree retains a trunk');
            assert(queue.some(pixel => bitmap.pixels[pixel] === green), 'every tree retains native foliage');
        }
        assert.equal(trees.length, count, 'each tree has its own silhouette');
        assert(new Set(trees.map(tree => tree.height)).size > 1, 'trees have different sizes');
        assert(new Set(trees.map(tree => tree.x)).size > 2 && new Set(trees.map(tree => tree.y)).size > 2, 'trees are scattered across the tile');
        assert(bitmap.alpha.filter(value => !value).length > bitmap.alpha.length / 2, 'terrain remains visible between the trees');
    }
    for (const count of [6, 10]) assert.notDeepEqual(resources.composePieceTileBitmap(icons, 153, 0, 0, count, 0, 0),
        resources.composePieceTileBitmap(icons, 153, 0, 0, count, 1, 0), 'neighboring map tiles have different artwork');
    for (const [id, tunnel, roll, count] of [[151, 0, 0, 6], [153, 1, 0, 6], [153, 0, 1, 10], [153, 0, 0, 5], [153, 0, 0, 7]])
        assert.throws(() => resources.composePieceTileBitmap(icons, id, tunnel, roll, count), /pine tree group artwork/);
});
test('barrel roll ramp artwork distinguishes the concrete entry, grille and launch direction', () => {
    const vertical = resources.composePieceTileBitmap(new Map(), 85, 0, 1);
    const horizontal = resources.composePieceTileBitmap(new Map(), 86, 0, 1);
    assert.equal(vertical.width, 15); assert.equal(vertical.height, 30);
    assert.equal(horizontal.width, 30); assert.equal(horizontal.height, 15);
    let grilleHoles = 0, concrete = 0, reversed = 0;
    for (let y = 0; y < vertical.height; y++) for (let x = 0; x < vertical.width; x++) {
        const index = y * vertical.width + x;
        const rotated = x * horizontal.width + vertical.height - 1 - y;
        assert.equal(vertical.pixels[index], horizontal.pixels[rotated]);
        assert.equal(vertical.alpha[index], horizontal.alpha[rotated]);
        grilleHoles += y >= 15 && x > 3 && x < 11 && !vertical.alpha[index];
        concrete += y < 15 && x > 3 && x < 11 && !!vertical.alpha[index];
        reversed += vertical.pixels[index] !== vertical.pixels[vertical.pixels.length - 1 - index] ||
            vertical.alpha[index] !== vertical.alpha[vertical.alpha.length - 1 - index];
    }
    assert(grilleHoles > 0 && concrete > 0 && reversed > 0);
    for (const [id, tunnel, flag] of [[85, 0, 2], [85, 1, 1], [115, 0, 1]])
        assert.throws(() => resources.composePieceTileBitmap(new Map(), id, tunnel, flag), /barrel roll ramp artwork/);
});
test('barrel ramp arrows and entry tiles match native travel in every saved orientation', () => {
    const TILE_PIXELS = 15, YELLOW = 14, BLACK = 0;
    // Native yaw zero launches toward map south, then west, north and east.
    // These vectors describe route travel, independently of icon composition.
    const launchDirections = [[0, 1], [-1, 0], [0, -1], [1, 0]];
    function rotateClockwise(bitmap) {
        const result = { width: bitmap.height, height: bitmap.width,
            pixels: new Uint8Array(bitmap.pixels.length), alpha: new Uint8Array(bitmap.alpha.length) };
        for (let y = 0; y < bitmap.height; y++) for (let x = 0; x < bitmap.width; x++) {
            const from = y * bitmap.width + x;
            const to = x * result.width + bitmap.height - 1 - y;
            result.pixels[to] = bitmap.pixels[from]; result.alpha[to] = bitmap.alpha[from];
        }
        return result;
    }
    function displayedBitmap(object) {
        const entry = { ...model.catalog.find(piece => piece.id === object.id), rollRamp: object.rollRamp };
        const display = model.pieceDisplayVariant(entry, object.rotation);
        let bitmap = resources.composePieceTileBitmap(new Map(), display.piece.id, 0, 1);
        for (let turn = 0; turn < display.rotation; turn++) bitmap = rotateClockwise(bitmap);
        return bitmap;
    }
    for (const id of [85, 86]) for (let rotation = 0; rotation < 4; rotation++) {
        const doc = new model.Document(4, 4);
        // placement() is also used by the live placement preview.
        const preview = doc.placement(id, 1, 1, 0, rotation, 0, 0, 1);
        doc.place(id, 1, 1, 0, rotation, 0, 0, 1);
        const loaded = model.decodeCstrk(model.encodeCstrk(doc)).objects[0];
        assert.deepEqual(loaded, preview);
        const bitmap = displayedBitmap(loaded);
        assert.deepEqual(bitmap, displayedBitmap(preview));
        assert.equal(bitmap.width, loaded.width * TILE_PIXELS);
        assert.equal(bitmap.height, loaded.height * TILE_PIXELS);
        const nativeYaw = ((id === 86 ? 1 : 0) + rotation) % launchDirections.length;
        const [dx, dy] = launchDirections[nativeYaw], length = TILE_PIXELS * 2;
        const startX = (bitmap.width - 1 - dx * (length - 1)) / 2;
        const startY = (bitmap.height - 1 - dy * (length - 1)) / 2;
        function pixel(along, across = 0) {
            const x = startX + dx * along + dy * across;
            const y = startY + dy * along - dx * across;
            return y * bitmap.width + x;
        }
        // Tail, forward-pointing tip and wings must face the physical lip.
        for (const [along, across] of [[0, 0], [4, 0], [2, -2], [2, 2]])
            assert.equal(bitmap.pixels[pixel(along, across)], YELLOW, id + ':' + rotation + ': entry arrow');
        for (const across of [-2, 2]) assert.notEqual(bitmap.pixels[pixel(6, across)], YELLOW);
        let holes = 0, blackGrille = 0, asphaltDashes = 0, grilleDashes = 0;
        for (let along = 5; along < length - 1; along++) for (let across = -2; across <= 2; across++) {
            const index = pixel(along, across);
            if (along < TILE_PIXELS) {
                assert.equal(bitmap.alpha[index], 255, id + ':' + rotation + ': solid approach');
                asphaltDashes += bitmap.pixels[index] === YELLOW;
            } else {
                holes += !bitmap.alpha[index];
                blackGrille += bitmap.alpha[index] && bitmap.pixels[index] === BLACK;
                grilleDashes += bitmap.pixels[index] === YELLOW;
            }
        }
        assert(holes > 0 && blackGrille > 0 && asphaltDashes > 0 && grilleDashes > 0);
    }
    const selected = model.library.find(piece => piece.rollRamp);
    const cardinalDirections = [[0, -1], [1, 0], [0, 1], [-1, 0]];
    for (let direction = 0; direction < cardinalDirections.length; direction++) {
        const variant = model.pieceVariant(selected, direction);
        const nativeYaw = ((variant.piece.id === 86 ? 1 : 0) + variant.rotation) % launchDirections.length;
        assert.deepEqual(launchDirections[nativeYaw], cardinalDirections[direction],
            'North/East/South/West controls must select actual launch travel');
    }
});
test('all corkscrew variations preserve dirt and ice surfaces through save and reload', () => {
    for (const entry of model.catalog.filter(p => [32, 33, 35].includes(p.physical))) {
        for (const surface of [1, 2]) for (let rotation = 0; rotation < 4; rotation++) {
            const doc = new model.Document(4, 4);
            doc.place(entry.id, 1, 1, surface, rotation);
            const loaded = model.decodeCstrk(model.encodeCstrk(doc));
            assert.equal(loaded.objects[0].surface, surface);
            assert.deepEqual(loaded.snapshot(), doc.snapshot());
        }
    }
});
test('scenery accepts every road selection and new placements store the neutral surface', () => {
    for (const entry of model.catalog.filter(p => p.decoration)) for (const surface of [0, 1, 2]) {
        const doc = new model.Document(4, 4), placed = doc.place(entry.id, 1, 1, surface);
        assert.equal(placed.surface, 0);
        assert.deepEqual(doc.validate(), []);
        // Surface values already present in a file are accepted and ignored for scenery.
        placed.surface = surface;
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot());
    }
});
test('strict ASCII notes enforce the 8000-character bound', () => {
    const doc = new model.Document(); doc.setNotes('A'.repeat(8000));
    assert.throws(() => doc.setNotes('A'.repeat(8001)), /8000/);
    for (const invalid of ['café', '\u0000', '\u007f', 'track 🏁']) assert.throws(() => doc.setNotes(invalid), /ASCII/);
});
test('horizons are validated edits with undo, redo, and no-op history preservation', () => {
    const doc = new model.Document(4, 4);
    assert.equal(doc.horizon, 0);
    assert.deepEqual(model.HORIZONS, ['Desert', 'Tropical', 'Alpine', 'City', 'Country']);
    doc.setNotes('Keep these notes');
    const original = doc.snapshot();
    for (let horizon = 1; horizon < model.HORIZONS.length; horizon++) {
        doc.setHorizon(horizon);
        assert.equal(doc.horizon, horizon);
        assert.equal(doc.notes, original.notes);
        assert.equal(doc.history.at(-1).label, 'Change horizon');
    }
    for (let horizon = model.HORIZONS.length - 2; horizon >= 0; horizon--) {
        assert(doc.undo()); assert.equal(doc.horizon, horizon);
    }
    assert.deepEqual(doc.snapshot(), original);
    doc.setHorizon(doc.horizon);
    assert.equal(doc.canRedo, true);
    assert(doc.redo()); assert.equal(doc.horizon, 1);
    const before = doc.snapshot(), history = doc.history.length;
    for (const invalid of [-1, model.HORIZONS.length, 1.5, '2', null])
        assert.throws(() => doc.setHorizon(invalid), /horizon/);
    assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
});
test('Shore paints every distinct material pair and corner with exact storage and undo/redo', () => {
    const water = model.DEFAULT_CORNER_SURFACE;
    const headerSize = 32, cornerSurfaceShift = 3;
    for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) {
        for (let secondary = 0; secondary < model.TERRAIN_SURFACES.length; secondary++) {
            if (surface === secondary) continue;
            for (let direction = 1; direction <= 4; direction++) {
                const doc = new model.Document(2, 2); doc.setNotes('Mixed surfaces');
                const before = doc.snapshot();
                doc.paint(0, 0, surface, direction, secondary);
                const expected = { surface, halfWaterCorner: direction };
                if (secondary !== water) expected.cornerSurface = secondary;
                assert.deepEqual(doc.cells[0], expected);
                assert.equal(doc.version, model.VERSION);
                const after = doc.snapshot(), encoded = model.encodeCstrk(doc);
                const cornerByte = headerSize + doc.vertices.length + 1;
                assert.equal(encoded[cornerByte], direction | ((secondary ^ water) << cornerSurfaceShift));
                assert.deepEqual(model.decodeCstrk(encoded).snapshot(), after);
                assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
                assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
                doc.paint(0, 0, surface);
                assert.deepEqual(doc.cells[0], { surface, halfWaterCorner: 0 });
                doc.cells[0].cornerSurface = model.TERRAIN_SURFACES.length;
                const cleared = model.encodeCstrk(doc);
                assert.equal(cleared[cornerByte], 0);
                assert.deepEqual(model.decodeCstrk(cleared).cells[0], { surface, halfWaterCorner: 0 });
                assert(doc.undo()); assert.deepEqual(doc.cells[0], expected);
                doc.level(0, 0, 1, surface);
                assert.deepEqual(doc.cells[0], { surface, halfWaterCorner: 0 });
            }
        }
    }
});
test('square paint brushes repaint exactly their footprint without changing heights or track elements', () => {
    assert.deepEqual(model.PAINT_BRUSH_SIZES, [1, 2, 4, 8]);
    for (const size of model.PAINT_BRUSH_SIZES) for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) {
        const doc = new model.Document(10, 10);
        doc.vertices.fill(2);
        doc.cells = doc.cells.map(() => {
            const cell = { surface: (surface + 1) % model.TERRAIN_SURFACES.length, halfWaterCorner: 2 };
            if (surface !== model.DEFAULT_CORNER_SURFACE) cell.cornerSurface = surface;
            return cell;
        });
        doc.place(4, 2, 2);
        const before = doc.snapshot(), history = doc.history.length;
        doc.paintArea(1, 1, size, surface);
        for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) {
            const expected = x >= 1 && x < 1 + size && y >= 1 && y < 1 + size
                ? { surface, halfWaterCorner: 0 } : before.cells[y * doc.width + x];
            assert.deepEqual(doc.cells[y * doc.width + x], expected, size + 'x' + size + ' cell ' + x + ',' + y);
        }
        assert.deepEqual(Array.from(doc.vertices), before.vertices);
        assert.deepEqual(doc.objects, before.objects);
        assert.equal(doc.history.length, history + 1);
        const after = doc.snapshot();
        assert.deepEqual(doc.validate(), []);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
    }
    const single = new model.Document(3, 3), square = new model.Document(3, 3);
    single.paint(1, 1, 3); square.paintArea(1, 1, 1, 3);
    assert.deepEqual(square.snapshot(), single.snapshot());
});
test('paint brushes clip to rectangular map edges and work on maps smaller than the brush', () => {
    for (const size of model.PAINT_BRUSH_SIZES) for (const [x, y] of [[0, 0], [4, 3], [3, 1], [0, 2]]) {
        const doc = new model.Document(5, 4);
        doc.paintArea(x, y, size, 2);
        assert.equal(doc.cells.filter(cell => cell.surface === 2).length,
            Math.min(size, doc.width - x) * Math.min(size, doc.height - y));
        for (let row = 0; row < doc.height; row++) for (let column = 0; column < doc.width; column++) {
            const painted = column >= x && column < x + size && row >= y && row < y + size;
            assert.equal(doc.cells[row * doc.width + column].surface, painted ? 2 : 0);
        }
    }
    const tiny = new model.Document(1, 1);
    tiny.paintArea(0, 0, 4, 3);
    assert.deepEqual(tiny.cells, [{ surface: 3, halfWaterCorner: 0 }]);
    assert.equal(tiny.history.length, 1);
});
test('paint brush validation is atomic both before a stroke and after earlier edits', () => {
    const doc = new model.Document(5, 4);
    doc.setNotes('future'); doc.undo();
    const before = doc.snapshot();
    const invalid = [
        ...[-1, 0, 3, 5, 1.5, null, '2', NaN].map(size => [0, 0, size, 2]),
        ...[-1, model.TERRAIN_SURFACES.length, 1.5, null].map(surface => [0, 0, 2, surface]),
        [-1, 0, 2, 2], [5, 0, 2, 2], [0, -1, 2, 2], [0, 4, 2, 2], [.5, 0, 2, 2], [0, null, 2, 2]
    ];
    for (const args of invalid) {
        assert.throws(() => doc.paintArea(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), before);
        assert.equal(doc.history.length, 0); assert.equal(doc.canRedo, true);
    }
    doc.beginTransaction('Terrain stroke'); doc.paintArea(1, 1, 2, 2);
    const earlier = doc.snapshot();
    for (const args of invalid) {
        assert.throws(() => doc.paintArea(...args), /Invalid/);
        assert.deepEqual(doc.snapshot(), earlier);
        assert.notEqual(doc.pending, null);
    }
    doc.endTransaction(); assert.equal(doc.history.length, 1);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
});
test('overlapping paint brushes share drag undo and cancellation while no-op painting preserves redo', () => {
    const doc = new model.Document(8, 8), before = doc.snapshot();
    doc.beginTransaction('Terrain stroke');
    doc.paintArea(1, 1, 2, 2); doc.paintArea(2, 2, 4, 2); doc.paintArea(7, 7, 1, 2);
    doc.endTransaction();
    assert.equal(doc.history.length, 1);
    assert.equal(doc.cells.filter(cell => cell.surface === 2).length, 20);
    const after = doc.snapshot();
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
    doc.beginTransaction('Terrain stroke'); doc.paintArea(0, 0, 4, 3); doc.cancelTransaction();
    assert.deepEqual(doc.snapshot(), after); assert.equal(doc.history.length, 1);
    const clean = new model.Document(4, 4);
    clean.setNotes('future'); clean.undo(); clean.paintArea(0, 0, 4, 0);
    assert.equal(clean.history.length, 0); assert.equal(clean.canRedo, true);
});
test('lower surface paints every flat elevation and preserves uniform hills through all four transitions', () => {
    const water = model.DEFAULT_CORNER_SURFACE, maximumLevel = 4, corners = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let target = 0; target < model.TERRAIN_SURFACES.length; target++) {
        for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) for (let base = 0; base <= maximumLevel; base++) {
            const flat = new model.Document(1, 1); flat.vertices.fill(base); flat.paint(0, 0, surface);
            const original = flat.snapshot(), history = flat.history.length;
            assert.equal(flat.paintLowerSurface(0, 0, target), surface !== target);
            assert.deepEqual(flat.cells[0], { surface: target, halfWaterCorner: 0 });
            assert.deepEqual(Array.from(flat.vertices), original.vertices);
            assert.equal(flat.history.length, history + (surface !== target));
            if (surface !== target) { assert(flat.undo()); assert.deepEqual(flat.snapshot(), original); assert(flat.redo()); }
            for (let secondary = 0; secondary < model.TERRAIN_SURFACES.length; secondary++) {
                if (secondary === surface) continue;
                for (let direction = 1; direction <= corners.length; direction++) {
                    const mixed = new model.Document(1, 1); mixed.vertices.fill(base); mixed.paint(0, 0, surface, direction, secondary);
                    const before = mixed.snapshot();
                    assert.equal(mixed.paintLowerSurface(0, 0, target), true);
                    assert.deepEqual(mixed.cells[0], { surface: target, halfWaterCorner: 0 });
                    assert.deepEqual(Array.from(mixed.vertices), before.vertices);
                    assert.deepEqual(model.decodeCstrk(model.encodeCstrk(mixed)).snapshot(), mixed.snapshot());
                    assert(mixed.undo()); assert.deepEqual(mixed.snapshot(), before);
                }
            }
            if (base === maximumLevel) continue;
            for (let high = 0; high < corners.length; high++) {
                const doc = new model.Document(1, 1), [x, y] = corners[high];
                doc.vertices.fill(base); doc.raise(x, y); doc.paint(0, 0, surface);
                const before = doc.snapshot(), steps = doc.history.length;
                assert.equal(doc.paintLowerSurface(0, 0, target), surface !== target);
                const expected = surface === target ? { surface, halfWaterCorner: 0 }
                    : { surface, halfWaterCorner: (high + 2) % corners.length + 1 };
                if (surface !== target && target !== water) expected.cornerSurface = target;
                assert.deepEqual(doc.cells[0], expected);
                assert.deepEqual(Array.from(doc.vertices), before.vertices);
                assert.deepEqual(doc.objects, before.objects);
                assert.equal(doc.history.length, steps + (surface !== target));
                const after = doc.snapshot();
                assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
                if (surface !== target) {
                    assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
                    assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
                }
            }
        }
    }
});
test('lower surface preserves both aligned hill representations at every transition', () => {
    const water = model.DEFAULT_CORNER_SURFACE, maximumLevel = 4, corners = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let target = 0; target < model.TERRAIN_SURFACES.length; target++) for (let base = 0; base < maximumLevel; base++) {
        for (let high = 0; high < corners.length; high++) {
            const low = (high + 2) % corners.length, [x, y] = corners[high];
            for (let hill = 0; hill < model.TERRAIN_SURFACES.length; hill++) {
                for (let ground = 0; ground < model.TERRAIN_SURFACES.length; ground++) {
                    if (hill === ground) continue;
                    for (const secondaryHill of [false, true]) {
                        const doc = new model.Document(1, 1); doc.vertices.fill(base); doc.raise(x, y);
                        doc.paint(0, 0, secondaryHill ? ground : hill, (secondaryHill ? high : low) + 1, secondaryHill ? hill : ground);
                        doc.setNotes('future'); doc.undo();
                        const before = doc.snapshot(), history = doc.history.length;
                        assert.equal(doc.paintLowerSurface(0, 0, target), ground !== target);
                        const expected = ground === target ? before.cells[0] : hill === target ? { surface: target, halfWaterCorner: 0 }
                            : { surface: hill, halfWaterCorner: low + 1 };
                        if (ground !== target && hill !== target && target !== water) expected.cornerSurface = target;
                        assert.deepEqual(doc.cells[0], expected);
                        assert.deepEqual(Array.from(doc.vertices), before.vertices);
                        assert.equal(doc.history.length, history + (ground !== target));
                        assert.equal(doc.canRedo, ground === target);
                        const after = doc.snapshot();
                        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
                        if (ground !== target) {
                            assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
                            assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
                        }
                    }
                }
            }
        }
    }
});
test('lower surface rejects crossing hill materials atomically rather than repainting either material', () => {
    const maximumLevel = 4, corners = [[0, 0], [1, 0], [1, 1], [0, 1]];
    for (let target = 0; target < model.TERRAIN_SURFACES.length; target++) for (let base = 0; base < maximumLevel; base++) {
        for (let high = 0; high < corners.length; high++) for (const offset of [1, 3]) {
            for (let primary = 0; primary < model.TERRAIN_SURFACES.length; primary++) {
                for (let secondary = 0; secondary < model.TERRAIN_SURFACES.length; secondary++) {
                    if (primary === secondary) continue;
                    const doc = new model.Document(1, 1), [x, y] = corners[high];
                    doc.vertices.fill(base); doc.raise(x, y); doc.paint(0, 0, primary, (high + offset) % corners.length + 1, secondary);
                    doc.setNotes('future'); doc.undo();
                    const before = doc.snapshot(), history = doc.history.length, saved = model.encodeCstrk(doc);
                    assert.throws(() => doc.paintLowerSurface(0, 0, target), /cannot preserve both hill materials/);
                    assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
                    assert.equal(doc.canRedo, true); assert.equal(doc.pending, null);
                    assert.deepEqual(model.encodeCstrk(doc), saved);
                }
            }
        }
    }
});
test('lower surface validates materials and skips unsupported terrain without consuming redo', () => {
    const maximumLevel = 4, cornerCount = 4, profileCount = 1 << cornerCount;
    for (let target = 0; target < model.TERRAIN_SURFACES.length; target++) {
        for (let base = 0; base <= maximumLevel; base++) for (let mask = 0; mask < profileCount - 1; mask++) {
            const heights = Array.from({ length: cornerCount }, (_, corner) => base + !!(mask & (1 << corner)));
            if (!model.terrainProfile(heights) || (mask === 0 || heights.filter(height => height > base).length === 1)) continue;
            const doc = new model.Document(1, 1);
            doc.vertices.set([heights[0], heights[1], heights[3], heights[2]]);
            doc.paint(0, 0, 2, 2, 1); doc.setNotes('future'); doc.undo();
            const before = doc.snapshot(), history = doc.history.length, saved = model.encodeCstrk(doc);
            assert.equal(doc.paintLowerSurface(0, 0, target), false);
            assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
            assert.equal(doc.canRedo, true); assert.equal(doc.pending, null);
            assert.deepEqual(model.encodeCstrk(doc), saved);
        }
        for (let level = 0; level <= maximumLevel; level++) {
            const flat = new model.Document(1, 1); flat.vertices.fill(level); flat.paintLowerSurface(0, 0, target);
            flat.setNotes('future'); flat.undo();
            const before = flat.snapshot(), history = flat.history.length;
            assert.equal(flat.paintLowerSurface(0, 0, target), false);
            assert.deepEqual(flat.snapshot(), before); assert.equal(flat.history.length, history);
            assert.equal(flat.canRedo, true);
            for (const [x, y] of [[-1, 0], [0, -1], [1, 0], [0, 1]]) assert.throws(() => flat.paintLowerSurface(x, y, target), /tile/);
            for (const invalid of [-1, model.TERRAIN_SURFACES.length, 1.5, null, undefined, '2', NaN]) {
                assert.throws(() => flat.paintLowerSurface(0, 0, invalid), /terrain surface/);
                flat.vertices.fill(maximumLevel);
                assert.throws(() => flat.paintLowerSurface(0, 0, invalid), /terrain surface/);
                flat.vertices.fill(level);
            }
            assert.deepEqual(flat.snapshot(), before); assert.equal(flat.canRedo, true);
        }
    }
});
test('lower surface drag edits undo together and preserve terrain geometry and track objects', () => {
    const maximumLevel = 4;
    for (let target = 0; target < model.TERRAIN_SURFACES.length; target++) for (let base = 0; base < maximumLevel; base++) {
        const doc = new model.Document(4, 4); doc.vertices.fill(base); doc.raise(2, 2); doc.place(4, 0, 0);
        const originalSurface = (target + 1) % model.TERRAIN_SURFACES.length;
        for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) doc.paint(x, y, originalSurface);
        doc.setNotes('Keep the hills and roads'); doc.setHorizon(2);
        const before = doc.snapshot(), history = doc.history.length;
        doc.beginTransaction('Terrain stroke');
        for (const [x, y] of [[1, 1], [2, 1], [2, 2], [1, 2], [0, 0], [3, 3]]) {
            assert.equal(doc.paintLowerSurface(x, y, target), true);
            assert.equal(doc.paintLowerSurface(x, y, target), false);
        }
        assert.equal(doc.endTransaction(), true); assert.equal(doc.history.length, history + 1);
        const after = doc.snapshot();
        assert.deepEqual(after.vertices, before.vertices); assert.deepEqual(after.objects, before.objects);
        assert.equal(after.notes, before.notes); assert.equal(after.horizon, before.horizon);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), after);
        assert(doc.undo()); assert.deepEqual(doc.snapshot(), before);
        assert(doc.redo()); assert.deepEqual(doc.snapshot(), after);
        doc.setNotes('future'); doc.undo();
        doc.beginTransaction('Terrain stroke'); doc.paintLowerSurface(0, 0, target); doc.paintLowerSurface(1, 1, target);
        assert.equal(doc.endTransaction(), false); assert.equal(doc.canRedo, true);
        doc.paint(2, 2, 2, 2, 1);
        const mixed = doc.snapshot(), mixedHistory = doc.history.length;
        doc.beginTransaction('Terrain stroke'); doc.paintLowerSurface(3, 0, target);
        const earlierTile = doc.snapshot();
        assert.throws(() => doc.paintLowerSurface(2, 2, target), /cannot preserve both hill materials/);
        assert.deepEqual(doc.snapshot(), earlierTile);
        doc.cancelTransaction(); assert.deepEqual(doc.snapshot(), mixed);
        assert.equal(doc.history.length, mixedHistory);
    }
});
test('Shore rejects matching or invalid materials atomically and in stored tracks', () => {
    const water = model.DEFAULT_CORNER_SURFACE;
    const headerSize = 32;
    const doc = new model.Document(2, 2);
    doc.setNotes('future'); doc.undo();
    const before = doc.snapshot();
    for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) {
        assert.throws(() => doc.paint(0, 0, surface, 1, surface), /different surfaces/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.canRedo, true);
    }
    for (const invalid of [-1, model.TERRAIN_SURFACES.length, 1.5, null]) {
        assert.throws(() => doc.paint(0, 0, 0, 1, invalid), /corner surface/);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.canRedo, true);
    }
    for (let direction = 1; direction <= 4; direction++) {
        for (let surface = 0; surface < model.TERRAIN_SURFACES.length; surface++) {
            doc.cells[0] = { surface, halfWaterCorner: direction, cornerSurface: surface };
            assert.throws(() => model.encodeCstrk(doc), /terrain/);
        }
        doc.cells[0] = { surface: 0, halfWaterCorner: direction };
        const encoded = model.encodeCstrk(doc), cornerByte = headerSize + doc.vertices.length + 1;
        assert.equal(encoded[cornerByte], direction); assert.equal(encoded[8], model.VERSION);
        assert.deepEqual(model.encodeCstrk(model.decodeCstrk(encoded)), encoded);
        const matching = encoded.slice(); matching[cornerByte - 1] = water;
        assert.throws(() => model.decodeCstrk(matching), /terrain/);
        for (const badCorner of [5, 8, 32, 255]) {
            const corrupt = encoded.slice(); corrupt[cornerByte] = badCorner;
            assert.throws(() => model.decodeCstrk(corrupt), /terrain/);
        }
    }
    doc.cells[0] = { surface: water, halfWaterCorner: 1 };
    assert.throws(() => model.encodeCstrk(doc), /terrain/);
});
test('custom horizons preserve UTF-8 filenames, builtin fallback and complete undo history', () => {
    const doc = new model.Document(4, 4); doc.setHorizon(4); doc.history = [];
    const baseline = doc.snapshot(), filename = '  Északi 🌄 hegyek .PNG';
    doc.setCustomHorizon(filename);
    assert.equal(doc.horizon, 4); assert.equal(doc.customHorizon, filename); assert.equal(doc.history.length, 1);
    const selected = doc.snapshot();
    doc.setCustomHorizon(filename); assert.equal(doc.history.length, 1, 'unchanged selection creates no undo step');
    doc.setHorizon(2); assert.equal(doc.customHorizon, ''); assert.equal(doc.horizon, 2);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), selected);
    assert(doc.undo()); assert.deepEqual(doc.snapshot(), baseline);
    assert(doc.redo()); assert.deepEqual(doc.snapshot(), selected);
    assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), selected);
    const restored = new model.Document(); restored.restore(selected); assert.deepEqual(restored.snapshot(), selected);
    const before = doc.snapshot(), history = doc.history.length;
    for (const invalid of ['.png', 'a.jpg', '../a.png', 'horizons/a.png', 'dir\\a.png', 'a?.png', 'a:.png',
        'a\0.png', 'a\u0085.png', '\ud800.png', 'x'.repeat(124) + '.png', 'é'.repeat(62) + '.png', null, 1]) {
        assert.throws(() => doc.setCustomHorizon(invalid), /horizon/i);
        assert.deepEqual(doc.snapshot(), before); assert.equal(doc.history.length, history);
    }
    for (const valid of ['x'.repeat(123) + '.png', 'é'.repeat(61) + '.png', ' .PNG', '\ufeffSky.png', 'Line\u2028Sky.png', 'Line\u2029Sky.png']) {
        doc.setCustomHorizon(valid); assert.equal(model.decodeCstrk(model.encodeCstrk(doc)).customHorizon, valid);
    }
    doc.version = model.CUSTOM_HORIZON_VERSION - 1; const old = doc.snapshot();
    assert.throws(() => doc.setCustomHorizon(filename), /require.*v15/); assert.deepEqual(doc.snapshot(), old);
    assert.throws(() => model.encodeCstrk(doc), /require.*v15/);
    doc.setHorizon(4); assert.equal(doc.customHorizon, ''); assert.doesNotThrow(() => model.encodeCstrk(doc));
});
test('CSTRK custom horizon trailer follows notes and rejects malformed or incompatible references', () => {
    const doc = new model.Document(4, 4); doc.place(4, 1, 1); doc.setNotes('Notes remain ASCII.'); doc.setHorizon(3);
    const original = model.encodeCstrk(doc), filename = 'Duna part.png', name = new TextEncoder().encode(filename);
    doc.setCustomHorizon(filename); const encoded = model.encodeCstrk(doc), view = new DataView(encoded.buffer);
    assert.equal(encoded.length, original.length + 2 + name.length);
    assert.equal(view.getUint32(28, true), encoded.length - 32);
    assert.deepEqual(encoded.subarray(32, original.length), original.subarray(32));
    assert.equal(view.getUint16(original.length, true), name.length);
    assert.deepEqual(encoded.subarray(original.length + 2), name);
    for (const version of [model.CUSTOM_HORIZON_VERSION, model.VERSION, 101]) {
        const bytes = encoded.slice(); new DataView(bytes.buffer).setUint16(8, version, true);
        const loaded = model.decodeCstrk(bytes); assert.equal(loaded.version, Math.max(model.VERSION, version)); assert.equal(loaded.customHorizon, filename);
        new DataView(bytes.buffer).setUint16(8, loaded.version, true);
        assert.deepEqual(model.encodeCstrk(loaded), bytes);
    }
    const old = encoded.slice(); new DataView(old.buffer).setUint16(8, model.CUSTOM_HORIZON_VERSION - 1, true);
    assert.throws(() => model.decodeCstrk(old), /require.*v15/);
    for (const length of [0, name.length - 1, name.length + 1, 128]) {
        const bytes = encoded.slice(); new DataView(bytes.buffer).setUint16(original.length, length, true);
        assert.throws(() => model.decodeCstrk(bytes), /horizon/i);
    }
    const invalidUtf8 = encoded.slice(); invalidUtf8[original.length + 2] = 0xc0;
    assert.throws(() => model.decodeCstrk(invalidUtf8), /UTF-8/);
    const invalidPath = encoded.slice(); invalidPath[original.length + 2] = 47;
    assert.throws(() => model.decodeCstrk(invalidPath), /horizon/i);
    const short = encoded.slice(0, original.length + 1); new DataView(short.buffer).setUint32(28, short.length - 32, true);
    assert.throws(() => model.decodeCstrk(short), /horizon/i);
    const extra = new Uint8Array(encoded.length + 1); extra.set(encoded); new DataView(extra.buffer).setUint32(28, extra.length - 32, true);
    assert.throws(() => model.decodeCstrk(extra), /horizon/i);
    for (const version of [3, 14, model.CUSTOM_HORIZON_VERSION]) {
        const bytes = original.slice(); new DataView(bytes.buffer).setUint16(8, version, true);
        const loaded = model.decodeCstrk(bytes); assert.equal(loaded.customHorizon, ''); assert.equal(loaded.horizon, 3);
        assert.equal(loaded.notes, doc.notes); assert.equal(model.encodeCstrk(loaded).length, original.length);
    }
});
test('CSTRK horizons round-trip in the current format without changing terrain or notes', () => {
    const doc = new model.Document(4, 4); doc.place(4, 1, 1); doc.setNotes('Horizon metadata');
    const original = model.encodeCstrk(doc);
    assert.equal(doc.version, model.VERSION);
    assert.equal(model.decodeCstrk(original).horizon, 0);
    for (let horizon = 0; horizon < model.HORIZONS.length; horizon++) {
        doc.setHorizon(horizon);
        const bytes = model.encodeCstrk(doc), view = new DataView(bytes.buffer);
        assert.equal(view.getUint16(8, true), model.VERSION);
        assert.equal(view.getUint32(12, true), horizon);
        assert.equal(bytes.length, original.length);
        assert.deepEqual(bytes.subarray(32), original.subarray(32));
        assert.deepEqual(model.decodeCstrk(bytes).snapshot(), doc.snapshot());
    }
    const invalidHorizon = original.slice(), header = new DataView(invalidHorizon.buffer);
    for (const invalid of [model.HORIZONS.length, 256, 0xffffffff]) {
        header.setUint32(12, invalid, true);
        assert.throws(() => model.decodeCstrk(invalidHorizon), /horizon/);
    }
    doc.horizon = model.HORIZONS.length;
    assert.throws(() => model.encodeCstrk(doc), /horizon/);
});
test('v3 tracks upgrade with their original overpass surfaces and reserve the new field until v4', () => {
    const source = new model.Document(4, 4); source.place(101, 1, 1, 2);
    const bytes = model.encodeCstrk(source), objectOffset = 32 + source.vertices.length + source.cells.length * 2;
    new DataView(bytes.buffer).setUint16(8, 3, true);
    const loaded = model.decodeCstrk(bytes);
    assert.equal(loaded.version, model.VERSION);
    assert.equal(loaded.objects[0].surface, 2); assert.equal(loaded.objects[0].lowerSurface, 2);
    assert.equal(new DataView(model.encodeCstrk(loaded).buffer).getUint16(8, true), model.VERSION);
    loaded.objects[0].lowerSurface = 1;
    assert.deepEqual(model.decodeCstrk(model.encodeCstrk(loaded)).snapshot(), loaded.snapshot());
    loaded.version = 3;
    assert.throws(() => model.encodeCstrk(loaded), /require.*version v4/);
    loaded.objects[0].lowerSurface = loaded.objects[0].surface;
    const legacyExport = model.encodeCstrk(loaded);
    assert.equal(new DataView(legacyExport.buffer).getUint16(8, true), 3);
    assert.equal(legacyExport[objectOffset + 12], 0);
    assert.equal(model.decodeCstrk(legacyExport).objects[0].lowerSurface, loaded.objects[0].surface);
    loaded.objects[0].lowerSurface = 0;
    assert.throws(() => model.encodeCstrk(loaded), /require.*version v4/);
    for (const id of [101, 102]) for (const surface of [0, 1, 2]) {
        const doc = new model.Document(4, 4); doc.place(id, 1, 1, surface);
        const legacy = model.encodeCstrk(doc); new DataView(legacy.buffer).setUint16(8, 3, true);
        const upgraded = model.decodeCstrk(legacy);
        assert.equal(upgraded.version, model.VERSION);
        assert.equal(upgraded.objects[0].surface, surface);
        assert.equal(upgraded.objects[0].lowerSurface, surface);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(upgraded)).snapshot(), upgraded.snapshot());
        doc.version = 3; doc.objects[0].lowerSurface = surface;
        const representable = model.encodeCstrk(doc), record = 32 + doc.vertices.length + doc.cells.length * 2;
        assert.equal(representable[record + 12], 0);
        assert.equal(model.decodeCstrk(representable).objects[0].lowerSurface, surface);
    }
    for (const offset of [12, 13, 14, 15]) {
        const invalid = bytes.slice(); invalid[objectOffset + offset] = 1;
        assert.throws(() => model.decodeCstrk(invalid), /element flags/);
    }
    for (const version of [model.CUSTOM_HORIZON_VERSION, model.VERSION, 101]) {
        const valid = bytes.slice(); new DataView(valid.buffer).setUint16(8, version, true);
        valid[objectOffset + 12] = 2;
        const doc = model.decodeCstrk(valid);
        assert.equal(doc.version, Math.max(model.VERSION, version)); assert.equal(doc.objects[0].lowerSurface, 2);
        new DataView(valid.buffer).setUint16(8, doc.version, true);
        assert.deepEqual(model.encodeCstrk(doc), valid);
        for (const offset of [13, 14, 15]) {
            const invalid = valid.slice(); invalid[objectOffset + offset] = 1;
            assert.throws(() => model.decodeCstrk(invalid), /element flags/);
        }
        const invalidSurface = valid.slice(); invalidSurface[objectOffset + 12] = 3;
        assert.throws(() => model.decodeCstrk(invalidSurface), /lower road surface/);
        const invalidPiece = valid.slice(); new DataView(invalidPiece.buffer).setUint16(objectOffset, 4, true);
        assert.throws(() => model.decodeCstrk(invalidPiece), /Only overpasses/);
    }
});
test('CSTRK version metadata preserves compatible newer revisions across loading and editing', () => {
    const doc = new model.Document(4, 4); doc.setHorizon(model.HORIZONS.indexOf('Country'));
    const original = model.encodeCstrk(doc);
    for (const version of [model.VERSION, model.VERSION + 1, 101, 0xffff]) {
        const bytes = original.slice(); new DataView(bytes.buffer).setUint16(8, version, true);
        const loaded = model.decodeCstrk(bytes);
        assert.equal(loaded.version, version); assert.equal(loaded.horizon, doc.horizon);
        assert.deepEqual(model.encodeCstrk(loaded), bytes);
        loaded.setNotes('Saved with version ' + version);
        assert(loaded.undo()); assert.equal(loaded.version, version);
        assert.deepEqual(model.encodeCstrk(loaded), bytes);
        assert(loaded.redo()); assert.equal(loaded.version, version);
        const saved = model.encodeCstrk(loaded);
        assert.equal(new DataView(saved.buffer).getUint16(8, true), version);
        assert.equal(model.decodeCstrk(saved).notes, loaded.notes);
        loaded.paint(0, 0, 0, 1, 1);
        assert.equal(loaded.version, version);
        const painted = model.encodeCstrk(loaded);
        assert.equal(new DataView(painted.buffer).getUint16(8, true), version);
        assert.deepEqual(model.decodeCstrk(painted).snapshot(), loaded.snapshot());
    }
    for (const version of [1, 2]) {
        const bytes = original.slice(); new DataView(bytes.buffer).setUint16(8, version, true);
        assert.throws(() => model.decodeCstrk(bytes), /Unsupported older.*version v[12]/);
        doc.version = version;
        assert.throws(() => model.encodeCstrk(doc), /Unsupported older.*version v[12]/);
    }
    const zeroVersion = original.slice(); new DataView(zeroVersion.buffer).setUint16(8, 0, true);
    assert.throws(() => model.decodeCstrk(zeroVersion), /version/);
    for (const invalid of [0, -1, 1.5, 0x10000]) {
        doc.version = invalid; assert.throws(() => model.encodeCstrk(doc), /version/);
    }
    const wrongHeader = original.slice(); new DataView(wrongHeader.buffer).setUint16(10, 33, true);
    assert.throws(() => model.decodeCstrk(wrongHeader), /header size/);
});
test('legacy TRK maps preserve their terrain, pieces and horizon when saved as CSTRK', () => {
    const fixtures = path.resolve(__dirname, '../../src/restunts/tests/fixtures/unit');
    for (const [name, horizon, objectCount] of [['flat-rectangle', 0, 54], ['helens', 1, 256], ['joes', 0, 104], ['skids', 1, 230]]) {
        const doc = model.decodeTrk(fs.readFileSync(path.join(fixtures, name + '.trk')));
        assert.deepEqual([doc.width, doc.height, doc.version, doc.horizon, doc.objects.length], [30, 30, model.VERSION, horizon, objectCount], name);
        assert.deepEqual(model.decodeCstrk(model.encodeCstrk(doc)).snapshot(), doc.snapshot(), name);
        assert.equal(doc.canUndo, false, name);
        if (name === 'helens') {
            for (const [x, y, corner] of [[22, 2, 4], [20, 2, 3], [3, 2, 2], [6, 0, 1]])
                assert.deepEqual(doc.cells[doc.cellIndex(x, y)], { surface: 0, halfWaterCorner: corner });
            assert.deepEqual(doc.cells[0], { surface: 3, halfWaterCorner: 0 });
            const slope = doc.objects.find(object => object.x === 12 && object.y === 3);
            assert.deepEqual([slope.id, slope.baseHeight, slope.slopeX, slope.slopeY], [5, 1, -1, 0]);
            const start = doc.objects.find(object => object.id === 179);
            assert.deepEqual([start.x, start.y, start.rotation], [16, 21, 0]);
        }
    }
});
test('TRK import uses native road materials and infers footprints with or without continuation bytes', () => {
    const bytes = Buffer.alloc(1802);
    bytes.set([14, 25, 65, 255, 2, 3]); // Dirt road, ice road, horizontal loop, and two car decorations.
    bytes[899] = 64; // Vertical loop at the far right of the top row.
    bytes[1801] = 153;
    const doc = model.decodeTrk(bytes);
    assert.deepEqual(doc.objects.map(({ id, x, y, surface, width, height }) => [id, x, y, surface, width, height]),
        [[64, 29, 0, 0, 1, 2], [14, 0, 29, 1, 1, 1], [25, 1, 29, 2, 1, 1], [65, 2, 29, 0, 2, 1]]);
    const bliss = Buffer.concat([bytes, Buffer.from('smdf\0\0\0\0titl\x03\0Map', 'ascii')]);
    assert.deepEqual(model.decodeTrk(bliss).snapshot(), doc.snapshot());
});
test('TRK import reports truncated maps and data the CSTRK model cannot represent', () => {
    const bytes = new Uint8Array(1802);
    assert.throws(() => model.decodeTrk(bytes.subarray(0, -1)), /legacy \.trk length/);
    assert.throws(() => model.decodeTrk(new Uint8Array(1803)), /legacy \.trk length/);
    bytes[900] = 5;
    assert.throws(() => model.decodeTrk(bytes), /legacy horizon/);
    bytes[900] = 0;
    bytes[901] = 19;
    assert.throws(() => model.decodeTrk(bytes), /legacy terrain 19 at column 1, row 1/);
    bytes[901] = 6;
    assert.throws(() => model.decodeTrk(bytes), /terrain heights do not match/);
    bytes[901] = 0;
    bytes[0] = 182;
    assert.throws(() => model.decodeTrk(bytes), /legacy track element 182 at column 1, row 30/);
    bytes.set([65, 5]);
    assert.throws(() => model.decodeTrk(bytes), /legacy track element 5 at column 2, row 30.*occupied/);
});
test('CSTRK round-trip preserves 90x90 terrain, surfaces, overlaps and notes', () => {
    const doc = new model.Document(); doc.raise(60, 60); doc.paint(59, 59, 2, 3);
    doc.place(11, 0, 0, 1); doc.place(151, 0, 1); doc.setNotes('Chocolate Stunts\r\nASCII\tmetadata');
    const data = model.encodeCstrk(doc), loaded = model.decodeCstrk(data);
    assert.deepEqual(loaded.snapshot(), doc.snapshot()); assert.equal(loaded.canUndo, false);
    assert.equal(data[8], model.VERSION); assert.equal(data[16], 90); assert.equal(new DataView(data.buffer).getUint32(28, true), data.length - 32);
    assert.throws(() => model.decodeCstrk(data.subarray(0, data.length - 1)), /truncated/);
    assert.throws(() => model.decodeCstrk(Uint8Array.from([...data, 0])), /truncated/);
    const invalid = data.slice(); invalid[32] = 5; assert.throws(() => model.decodeCstrk(invalid), /four levels|one level/);
    const horizon = data.slice(); horizon[12] = model.HORIZONS.length; assert.throws(() => model.decodeCstrk(horizon), /horizon/);
    const forged = data.slice(), objectOffset = 32 + doc.vertices.length + doc.cells.length * 2;
    forged[objectOffset + 8] = 15; assert.throws(() => model.decodeCstrk(forged), /catalog geometry|overlap/);
    const internal = data.slice(); internal[objectOffset] = 182; assert.throws(() => model.decodeCstrk(internal), /Unknown track element/);
});
test('tile artwork keeps road width and connectors when fill images are cropped', () => {
    const tileSize = 16, interiorSize = tileSize - 1, roadColor = 8, clearMask = 15;
    const make = (width, height, maskWidth, maskHeight) => ({ width, height,
        pixels: new Uint8Array(width * height),
        mask: { width: maskWidth, height: maskHeight, pixels: new Uint8Array(maskWidth * maskHeight).fill(clearMask) } });
    const vertical = make(tileSize, interiorSize, tileSize, tileSize);
    const horizontal = make(tileSize, 10, tileSize, tileSize);
    for (let y = 0; y < interiorSize; y++) for (let x = 6; x <= 10; x++) vertical.pixels[y * tileSize + x] = roadColor;
    for (let y = 5; y <= 9; y++) for (let x = 1; x < tileSize; x++) horizontal.pixels[y * tileSize + x] = roadColor;
    const up = resources.composeTileBitmap(vertical), across = resources.composeTileBitmap(horizontal);
    assert.deepEqual([up.width, up.height, across.width, across.height], [interiorSize, interiorSize, interiorSize, interiorSize]);
    for (let y = 0; y < interiorSize; y++) for (let x = 0; x < interiorSize; x++) {
        const north = y * interiorSize + x, east = x * interiorSize + interiorSize - 1 - y;
        assert.equal(up.pixels[north], across.pixels[east]);
        assert.equal(up.alpha[north], across.alpha[east]);
    }
    // A tunnel mask can retain black pixels below its cropped fill image.
    horizontal.mask.pixels[14 * tileSize + 7] = 0;
    const padded = resources.composeTileBitmap(horizontal), index = 14 * interiorSize + 6;
    assert.equal(padded.pixels[index], 0); assert.equal(padded.alpha[index], 255);
    assert.equal(padded.alpha[0], 0);
});
test('multi-tile artwork removes internal grid separators without breaking the road', () => {
    const tileSize = 16, interiorSize = tileSize - 1, roadColor = 8;
    const bitmap = { width: tileSize * 2, height: 10, pixels: new Uint8Array(tileSize * 2 * 10),
        mask: { width: tileSize * 2, height: tileSize, pixels: new Uint8Array(tileSize * tileSize * 2).fill(15) } };
    for (let y = 5; y <= 9; y++) for (let x = 1; x < bitmap.width; x++)
        if (x % tileSize) bitmap.pixels[y * bitmap.width + x] = roadColor;
    const result = resources.composeTileBitmap(bitmap);
    assert.deepEqual([result.width, result.height], [interiorSize * 2, interiorSize]);
    for (let x = 0; x < result.width; x++) {
        assert.equal(result.pixels[7 * result.width + x], roadColor);
        assert.equal(result.alpha[7 * result.width + x], 255);
        assert.equal(result.alpha[x], 0);
    }
    assert.throws(() => resources.composeTileBitmap({ ...bitmap, mask: { ...bitmap.mask, width: 15 } }), /artwork/);
    assert.throws(() => resources.composeTileBitmap({ ...bitmap, pixels: new Uint8Array(1) }), /artwork/);
});
test('tunnel with slalom artwork preserves the tunnel shell and adds only barrier foreground', () => {
    const nativeSize = 16, roadColor = 8, wallColor = 7, barrierColor = 15;
    function bitmap(kind) {
        const pixels = new Uint8Array(nativeSize * nativeSize), mask = new Uint8Array(pixels.length);
        mask.fill(255);
        function paint(x, y, color) { pixels[y * nativeSize + x + 1] = color; }
        for (let y = 0; y < nativeSize - 1; y++) {
            for (let x = 5; x <= 9; x++) paint(x, y, roadColor);
            if (kind === 'tunnel') { paint(3, y, wallColor); paint(11, y, wallColor); }
        }
        if (kind === 'slalom') for (let x = 5; x <= 7; x++) paint(x, 4, barrierColor);
        return { width: nativeSize, height: nativeSize, pixels,
            mask: { width: nativeSize, height: nativeSize, pixels: mask } };
    }
    const icons = new Map([[4, bitmap('road')], [5, bitmap('road')], [66, bitmap('tunnel')],
        [67, bitmap('tunnel')], [115, bitmap('slalom')], [116, bitmap('slalom')]]);
    for (const id of [115, 116]) {
        const combined = resources.composePieceTileBitmap(icons, id, 1);
        const at = (x, y) => combined.pixels[y * combined.width + x];
        assert.equal(at(3, 4), wallColor); assert.equal(at(11, 4), wallColor);
        assert.equal(at(6, 4), barrierColor); assert.equal(at(8, 4), roadColor);
        assert.equal(combined.alpha[4 * combined.width], 0);
        assert.deepEqual(resources.composePieceTileBitmap(icons, id, 0), resources.composeTileBitmap(icons.get(id)));
    }
    assert.throws(() => resources.composePieceTileBitmap(icons, 4, 1), /Invalid tunnel/);
});
test('slalom checkpoint artwork adds only the recolored banner to the slalom icon', () => {
    const nativeSize = 16, interiorSize = 15, roadColor = 8, white = 15;
    function bitmap() {
        return { width: nativeSize, height: nativeSize, pixels: new Uint8Array(nativeSize ** 2),
            mask: { width: nativeSize, height: nativeSize, pixels: new Uint8Array(nativeSize ** 2).fill(255) } };
    }
    const road = bitmap(), start = bitmap(), slalom = bitmap();
    const paint = (tile, x, y, color) => { tile.pixels[y * nativeSize + x + 1] = color; };
    for (const tile of [road, start, slalom]) for (let y = 0; y < interiorSize; y++)
        for (let x = 5; x <= 9; x++) paint(tile, x, y, roadColor);
    for (let y = 6; y <= 8; y++) for (let x = 3; x <= 11; x++) paint(start, x, y, white);
    paint(start, 7, 12, white);
    for (let x = 5; x <= 7; x++) paint(slalom, x, 4, white);
    for (let x = 7; x <= 9; x++) paint(slalom, x, 10, white);
    const icons = new Map([[1, start], [4, road], [115, slalom]]);
    const base = resources.composeTileBitmap(slalom);
    for (const [id, top, bottom, scale] of [[model.SLALOM_BLUE_CHECKPOINT_ID, 9, 9, 1],
        [model.SLALOM_RED_CHECKPOINT_ID, 12, 12, 1], [model.SLALOM_COMBINED_CHECKPOINT_ID, 9, 12, 2]]) {
        const tile = resources.composePieceTileBitmap(icons, id);
        assert.deepEqual([tile.width, tile.height], [base.width * scale, base.height * scale]);
        for (let y = 0; y < tile.height; y++) for (let x = 0; x < tile.width; x++) {
            const index = y * tile.width + x, source = Math.floor(y / scale) * base.width + Math.floor(x / scale);
            const banner = x >= 3 * scale && x < 12 * scale && y >= 6 * scale && y < 9 * scale;
            assert.equal(tile.pixels[index], banner ? (y < 7.5 * scale ? top : bottom) : base.pixels[source]);
            assert.equal(tile.alpha[index], banner ? 255 : base.alpha[source]);
        }
    }
});
test('RLE byte runs and canonical VLE decode with bounds checks', () => {
    assert.deepEqual(resources.decompress(Uint8Array.from([1, 4, 0, 0, 0, 0, 0, 0, 129, 255, 255, 4, 65])), Uint8Array.from([65, 65, 65, 65]));
    assert.deepEqual(resources.decompress(Uint8Array.from([2, 4, 0, 0, 1, 2, 65, 66, 0b01100000])), Uint8Array.from([65, 66, 66, 65]));
    assert.throws(() => resources.decompress(Uint8Array.from([2, 4, 0, 0, 1, 2, 65, 66])), /Truncated/);
});
test('planar bitmap expansion preserves high bits and channel mapping', () => {
    const shape = new Uint8Array(18); shape[0] = 1; shape[2] = 2; shape[12] = 2; shape[16] = 128; shape[17] = 1;
    const bitmap = resources.decodeShape(shape, true); assert.equal(bitmap.width, 8); assert.equal(bitmap.height, 2);
    assert.equal(bitmap.pixels[0], 2); assert.equal(bitmap.pixels[15], 2); assert.equal(bitmap.pixels[1], 0);
});

(async () => {
    // Optional local smoke test. Original copyrighted game resources are never fixtures.
    const directory = path.resolve(__dirname, '../../stunts');
    if (fs.existsSync(path.join(directory, 'TEDIT.PRE')) || fs.existsSync(path.join(directory, 'TEDIT.RES'))) {
        const files = new Map(fs.readdirSync(directory).filter(name => fs.statSync(path.join(directory, name)).isFile()).map(name => [name, fs.readFileSync(path.join(directory, name))]));
        const decoded = await resources.load(files);
        assert.equal(decoded.icons.size, 186); assert.equal(decoded.terrain.size, 19); assert.equal(decoded.palette.length, 768);
        assert(decoded.groups.find(g => g.id === 7).tiles.includes(60));
        for (const entry of model.catalog) {
            const tile = resources.composePieceTileBitmap(decoded.icons, entry.id);
            const pixelsPerTile = tile.width / entry.width;
            assert(Number.isInteger(pixelsPerTile));
            assert.equal(tile.height, entry.height * pixelsPerTile);
            if (model.isCropField(entry.id) || entry.id === model.COMBINED_CHECKPOINT_ID || entry.id === model.SLALOM_COMBINED_CHECKPOINT_ID)
                assert(pixelsPerTile >= 15, 'generated artwork may use finer detail');
            else assert.equal(pixelsPerTile, 15, 'native artwork keeps its original tile resolution');
            assert.equal(tile.pixels.length, tile.width * tile.height);
            assert.equal(tile.alpha.length, tile.pixels.length);
        }
        for (const [id, tunnelId] of [[115, 66], [116, 67]]) {
            const combined = resources.composePieceTileBitmap(decoded.icons, id, 1);
            const slalom = resources.composeTileBitmap(decoded.icons.get(id));
            const tunnel = resources.composeTileBitmap(decoded.icons.get(tunnelId));
            let walls = 0, barriers = 0;
            for (let index = 0; index < combined.pixels.length; index++) {
                walls += combined.alpha[index] && combined.pixels[index] === tunnel.pixels[index] &&
                    combined.pixels[index] !== slalom.pixels[index];
                barriers += combined.alpha[index] && combined.pixels[index] === slalom.pixels[index] &&
                    combined.pixels[index] !== tunnel.pixels[index];
            }
            assert(walls > 0 && barriers > 0, 'combined native icon includes both stunt parts');
        }
        const road = resources.composeTileBitmap(decoded.icons.get(4));
        assert.deepEqual(Array.from(road.alpha.slice(0, road.width)), Array.from(road.alpha.slice(-road.width)));
        const roadAcross = resources.composeTileBitmap(decoded.icons.get(5));
        for (let y = 0; y < road.height; y++) for (let x = 0; x < road.width; x++) {
            const original = y * road.width + x, rotated = x * road.width + road.height - 1 - y;
            assert.equal(road.pixels[original], roadAcross.pixels[rotated]);
            assert.equal(road.alpha[original], roadAcross.alpha[rotated]);
        }
        // Route metadata supplies every connector, including both levels of an overpass.
        const routeData = require('../../src/restunts/platform/wasm/track-editor-route-data.js');
        const exitSteps = [[0, 0, 0], [0, -1, 0], [0, 1, 2], [1, 0, 1], [-1, 0, 3],
            [1, -1, 0], [-1, 1, 3], [1, 1, 1], [2, 0, 1], [2, 1, 1],
            [1, 1, 2], [0, 2, 2], [1, 2, 2]];
        const tileSize = road.width, connectors = [];
        const roadWidth = Array.from(road.alpha.slice(0, tileSize)).filter(Boolean).length;
        for (const entry of model.catalog.filter(piece => !piece.decoration && piece.legacySurface <= 0)) {
            const routeId = model.isSlalomCheckpoint(entry.id) ? 115 : model.isCheckpoint(entry.id) ? 4 : entry.id;
            const routeIndex = routeData.objects[routeId].routeIndex;
            if (routeIndex === null) continue;
            const display = model.pieceDisplayVariant(entry);
            let tile = resources.composePieceTileBitmap(decoded.icons, display.piece.id);
            // Compare connector coverage in native tile units even when the
            // generated banner uses finer pixels for its exact half-height split.
            const scale = tile.width / (display.piece.width * tileSize);
            if (scale !== 1) {
                const normalized = { width: tile.width / scale, height: tile.height / scale,
                    alpha: new Uint8Array(tile.alpha.length / (scale * scale)) };
                for (let y = 0; y < normalized.height; y++) for (let x = 0; x < normalized.width; x++)
                    normalized.alpha[y * normalized.width + x] = tile.alpha[Math.floor((y + .5) * scale) * tile.width + Math.floor((x + .5) * scale)];
                tile = normalized;
            }
            for (let turn = 0; turn < display.rotation; turn++) {
                const rotated = { width: tile.height, height: tile.width, alpha: new Uint8Array(tile.alpha.length) };
                for (let y = 0; y < tile.height; y++) for (let x = 0; x < tile.width; x++)
                    rotated.alpha[x * rotated.width + tile.height - 1 - y] = tile.alpha[y * tile.width + x];
                tile = rotated;
            }
            const count = routeData.blocks[routeIndex].count;
            for (const block of routeData.blocks.slice(routeIndex, routeIndex + count)) {
                for (const end of ['entry', 'exit']) {
                    const [dx, dy, side] = exitSteps[block[end]];
                    const cellX = dx + (side === 1 ? -1 : side === 3 ? 1 : 0);
                    const cellY = dy + (side === 0 ? 1 : side === 2 ? -1 : 0);
                    const alpha = Array.from({ length: tileSize }, (_, offset) => {
                        const x = side === 1 ? (cellX + 1) * tileSize - 1 :
                            side === 3 ? cellX * tileSize : cellX * tileSize + offset;
                        const y = side === 0 ? cellY * tileSize :
                            side === 2 ? (cellY + 1) * tileSize - 1 : cellY * tileSize + offset;
                        assert(x >= 0 && x < tile.width && y >= 0 && y < tile.height);
                        return tile.alpha[y * tile.width + x];
                    });
                    connectors.push({ id: entry.id, name: entry.name, side, type: block[end + 'Type'], alpha });
                }
            }
        }
        let pairCount = 0;
        for (const first of connectors) for (const second of connectors) {
            if (first.type !== second.type || (first.side + 2) % 4 !== second.side) continue;
            const overlap = first.alpha.filter((alpha, offset) => alpha && second.alpha[offset]).length;
            assert(overlap >= roadWidth, first.name + ' (' + first.id + ') and ' + second.name +
                ' (' + second.id + ') must share a complete connector');
            pairCount++;
        }
        assert(pairCount > 0);
        console.log('PASS all ' + pairCount + ' compatible native artwork connector pairs align');
        console.log('PASS original local editor resources decode without bundling game data');
    }
})().catch(error => { console.error(error); process.exitCode = 1; });

// Keep independent overpass preview colors covered by the standard editor suite.
require('./test-overpass-icons.js');
