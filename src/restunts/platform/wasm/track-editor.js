/* Browser UI only. Geometry, validation, format and history live in the model. */
(function () {
    'use strict';
    const $ = id => document.getElementById(id);
    const canvas = $('track-canvas'), ctx = canvas.getContext('2d');
    const minimap = $('minimap'), mini = minimap.getContext('2d');
    const baseTile = 32, maximumTrackBytes = 4 * 1024 * 1024, maximumTrackNameLength = 14;
    const terrainGrassPalette = { ground: 2, raised: 10, contour: 7 };
    const terrainPaletteFallbacks = { 2: [0, 170, 0], 10: [85, 255, 85], 7: [170, 170, 170] };
    const terrainMaximumLevel = 4, paletteChannels = 3;
    const terrainContourMinimumSize = 12, terrainContourReferenceSize = 64, brushPreviewGridWidth = 1;
    const view = { x: 24, y: 24, zoom: 1, width: 0, height: 0 };
    const state = {
        ready: false, loading: false, doc: null, resources: null, folder: null, remembered: null,
        viewMode: '2d', preview: null, previewAssets: null, previewAssetsPromise: null,
        previewGeneration: 0, previewDirty: true, previewReset: true, previewLoading: false, previewError: false, previewAvailable: null,
        files: new Map(), diskNames: new Map(), customHorizons: [], customHorizonErrors: [], name: 'Untitled', saved: '', tool: 'place',
        rotation: 0, shoreDirection: 0, lowerSurface: null, paintSize: 1, levelSize: 1, raiseLowerSize: 1, pineSize: 1, selected: null, group: 1, panel: 'track', terrainTool: 'paint', hover: null, cursor: { x: 0, y: 0 }, space: false,
        drag: null, navigatorDrag: null, selection: null, clipboard: null, clipboardPreview: null, pineBrushPreview: null, sidebarCollapsed: false, dirty: false, frame: 0, iconCache: new Map(), lastMessage: ''
    };
    let model;
    const groupIcons = { 1: 'road', 4: 'stunts', 5: 'banked', 6: 'branch', 7: 'highway', 8: 'elevated', 9: 'corkscrew', 10: 'tree' };
    const groupLabels = { 1: 'Roads', 4: 'Stunts', 5: 'Banked', 6: 'Branches', 7: 'Highway', 8: 'Elevated', 9: 'Corkscrews', 10: 'Scenery' };
    function makeIcon(name) {
        const icon = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
        icon.setAttribute('class', 'icon'); icon.setAttribute('aria-hidden', 'true'); icon.setAttribute('focusable', 'false');
        const use = document.createElementNS('http://www.w3.org/2000/svg', 'use');
        use.setAttribute('href', '#i-' + name); icon.append(use); return icon;
    }
    function syncVisualControls() {
        const primarySurface = Number($('terrain-surface').value);
        if (Number($('shore-surface').value) === primarySurface) {
            $('shore-surface').value = String(primarySurface === model.DEFAULT_CORNER_SURFACE ? 0 : model.DEFAULT_CORNER_SURFACE);
        }
        document.querySelectorAll('[data-surface-for]').forEach(button => {
            button.setAttribute('aria-pressed', String($(button.dataset.surfaceFor).value === button.dataset.value));
        });
        document.querySelectorAll('[data-level]').forEach(button => {
            button.setAttribute('aria-pressed', String($('terrain-level').value === button.dataset.level));
        });
        document.querySelectorAll('[data-group]').forEach(button => {
            button.setAttribute('aria-pressed', String(Number(button.dataset.group) === state.group));
        });
        document.querySelectorAll('[data-piece-direction]').forEach(button => {
            button.setAttribute('aria-pressed', String(Number(button.dataset.pieceDirection) === state.rotation));
        });
        document.querySelectorAll('[data-shore-direction]').forEach(button => {
            button.setAttribute('aria-pressed', String(Number(button.dataset.shoreDirection) === state.shoreDirection));
        });
        document.querySelectorAll('[data-lower-surface]').forEach(button => {
            button.setAttribute('aria-pressed', String(Number(button.dataset.lowerSurface) === state.lowerSurface));
        });
        renderTerrainChoices();
    }
    function renderTerrainChoices() {
        const surface = Number($('terrain-surface').value);
        $('paint-preview-row').hidden = state.tool !== 'paint';
        $('lower-surface-row').hidden = state.tool !== 'paint';
        $('shore-direction-row').hidden = state.tool !== 'water-corner';
        $('level-options-row').hidden = state.tool !== 'level';
        $('level-brush-row').hidden = state.tool !== 'level';
        $('raise-lower-brush-row').hidden = state.tool !== 'raise' && state.tool !== 'lower';
        const cornerSurface = Number($('shore-surface').value);
        document.querySelectorAll('[data-surface-for="shore-surface"]').forEach(button => {
            button.hidden = Number(button.dataset.value) === surface;
        });
        document.querySelector('[data-tool="level"]').disabled = false;
        document.querySelectorAll('[data-paint-size]').forEach(button => {
            const size = Number(button.dataset.paintSize);
            button.title = 'Paint ' + model.TERRAIN_SURFACES[surface].toLowerCase() + ' (' + size + 'x' + size + ')';
            button.setAttribute('aria-label', button.title);
            button.setAttribute('aria-pressed', String(state.lowerSurface === null && state.paintSize === size));
            drawBrushPreview(button.querySelector('canvas'), surface, size);
        });
        document.querySelectorAll('[data-shore-direction]').forEach(button => {
            drawTerrainPreview(button.querySelector('canvas'), surface, 0, Number(button.dataset.shoreDirection) + 1, cornerSurface);
        });
        document.querySelectorAll('[data-level-size]').forEach(button => {
            const size = Number(button.dataset.levelSize), level = Number($('terrain-level').value);
            button.title = 'Level ' + size + 'x' + size + ' tiles to elevation ' + level;
            button.setAttribute('aria-label', button.title);
            button.setAttribute('aria-pressed', String(state.levelSize === size));
            drawBrushPreview(button.querySelector('canvas'), surface, size, level);
        });
        const raising = state.tool !== 'lower', action = raising ? 'Raise' : 'Lower';
        $('raise-lower-brush-row').querySelector('[role="group"]').setAttribute('aria-label', action + ' brush size');
        document.querySelectorAll('[data-raise-lower-size]').forEach(button => {
            const size = Number(button.dataset.raiseLowerSize);
            button.title = size === 1 ? action + ' the nearest corner by one level' : action + ' ' + size + 'x' + size + ' tiles by one level';
            button.setAttribute('aria-label', action + ' ' + size + 'x' + size + (size === 1 ? ' corner' : ' tiles'));
            button.setAttribute('aria-pressed', String(state.raiseLowerSize === size));
            drawBrushPreview(button.querySelector('canvas'), surface, size, raising ? 1 : 0);
        });
        $('level-options-row').querySelectorAll('[data-level] canvas').forEach(preview => {
            drawTerrainPreview(preview, surface, Number(preview.parentElement.dataset.level));
        });
    }
    function drawBrushPreview(preview, surface, size, level = 0) {
        drawTerrainPreview(preview, surface, level);
        if (size === 1) return;
        const c = preview.getContext('2d');
        c.strokeStyle = '#141c18'; c.lineWidth = brushPreviewGridWidth;
        c.beginPath();
        for (let tile = 1; tile < size; tile++) {
            const x = tile * preview.width / size, y = tile * preview.height / size;
            c.moveTo(x, 0); c.lineTo(x, preview.height);
            c.moveTo(0, y); c.lineTo(preview.width, y);
        }
        c.stroke();
    }
    function drawTerrainPreview(preview, surface, level = 0, halfWaterCorner = 0, cornerSurface = model.DEFAULT_CORNER_SURFACE) {
        const c = preview.getContext('2d');
        c.clearRect(0, 0, preview.width, preview.height);
        const doc = { width: 1, cells: [{ surface, halfWaterCorner, cornerSurface }], tileHeights: () => [level, level, level, level] };
        drawTerrain(c, doc, 0, 0, 0, 0, preview.width);
    }
    function drawPineBrushPreview(preview, piece, rotation, size) {
        const c = preview.getContext('2d'), tileWidth = preview.width / size, tileHeight = preview.height / size;
        c.clearRect(0, 0, preview.width, preview.height);
        c.fillStyle = '#365333'; c.fillRect(0, 0, preview.width, preview.height);
        for (let y = 0; y < size; y++) for (let x = 0; x < size; x++)
            drawPiece(c, piece, x * tileWidth, y * tileHeight, tileWidth, tileHeight, 0, rotation, true);
        c.strokeStyle = '#141c18'; c.lineWidth = brushPreviewGridWidth; c.beginPath();
        for (let tile = 1; tile < size; tile++) {
            c.moveTo(tile * tileWidth, 0); c.lineTo(tile * tileWidth, preview.height);
            c.moveTo(0, tile * tileHeight); c.lineTo(preview.width, tile * tileHeight);
        }
        c.stroke();
    }
    function renderSelection() {
        const variant = state.selected && model.pieceVariant(state.selected, state.rotation);
        const selected = variant && variant.piece, preview = $('selected-preview'), c = preview.getContext('2d');
        c.clearRect(0, 0, preview.width, preview.height);
        if (selected) {
            c.fillStyle = '#365333'; c.fillRect(0, 0, preview.width, preview.height);
            drawPiece(c, selected, 0, 0, preview.width, preview.height, Number($('road-surface').value), variant.rotation, true);
        }
        const pineGroup = Boolean(selected?.pineCount);
        $('pine-brush-row').hidden = !pineGroup;
        if (pineGroup) document.querySelectorAll('[data-pine-size]').forEach(button => {
            const size = Number(button.dataset.pineSize);
            button.title = 'Place ' + selected.name.toLowerCase() + ' in a ' + size + 'x' + size + ' area';
            button.setAttribute('aria-label', button.title);
            button.setAttribute('aria-pressed', String(state.pineSize === size));
            drawPineBrushPreview(button.querySelector('canvas'), selected, variant.rotation, size);
        });
        $('selected-piece').textContent = selected ? selected.name : 'No compatible pieces';
        document.querySelector('.selection-label').textContent = selected ? 'READY TO BUILD' : 'TRY ANOTHER SURFACE';
        const width = selected && (pineGroup ? state.pineSize : (variant.rotation % 2 ? selected.height : selected.width));
        const height = selected && (pineGroup ? state.pineSize : (variant.rotation % 2 ? selected.width : selected.height));
        $('selected-piece-meta').textContent = selected ? (selected.decoration ? 'Scenery' : (selected.physical === model.OVERPASS_PHYSICAL_MODEL ? 'Upper ' : '') + model.SURFACES[Number($('road-surface').value)]) + ' · ' + width + ' × ' + height + (pineGroup ? ' brush' : ' tiles') : 'Choose another road surface';
    }

    function message(text, error = false) {
        $('status').textContent = text;
        $('status').dataset.error = String(error);
        state.lastMessage = text;
    }
    function folderMessage(text) { $('folder-status').textContent = text; }
    function showDialog(id) {
        state.preview?.stop();
        const d = $(id);
        if (!d.open) d.showModal();
    }
    function closeDialog(id) { $(id).close(); if (state.viewMode === '2d') canvas.focus({ preventScroll: true }); }
    function previewMessage(text, error = false) {
        const output = $('preview-message');
        output.textContent = text; output.dataset.error = String(error); output.hidden = !text;
    }
    function previewStatus(status) {
        const recovered = state.previewAvailable === false && status.available;
        state.previewAvailable = status.available;
        if (recovered) queueMicrotask(() => {
            if (state.viewMode !== '3d' || state.previewLoading || state.previewError || document.querySelector('dialog[open]')) return;
            if (state.previewDirty || !state.preview.active) setViewMode('3d');
        });
        const fast = status.speedMultiplier === 3;
        $('preview-reset').disabled = state.previewLoading || !status.available;
        $('preview-speed').textContent = fast ? 'Running · 3×' : 'Walking · 1×';
        $('preview-speed').dataset.running = String(fast);
        if (state.viewMode !== '3d' || state.previewLoading || state.previewError) return;
        previewMessage(status.looking ? '' : status.message, !status.available);
    }
    function syncViewMode() {
        const preview = state.viewMode === '3d';
        $('view-2d').setAttribute('aria-pressed', String(!preview));
        $('view-3d').setAttribute('aria-pressed', String(preview));
        $('preview-view').hidden = !preview;
        canvas.hidden = preview;
        $('canvas-container').classList.toggle('is-preview', preview);
        for (const id of ['map-display-options', 'map-view-controls', 'map-toolbar-divider']) $(id).hidden = preview;
        $('preview-reset').hidden = !preview;
        $('preview-reset').disabled = state.previewLoading || !state.preview?.available;
        $('workspace-title').textContent = preview ? '3D preview' : 'Track canvas';
    }
    async function setViewMode(mode) {
        if (!state.ready || !state.doc) return;
        finishDrag(); finishNavigatorDrag();
        state.space = false; state.hover = null; updateCanvasCursor();
        state.viewMode = mode;
        const generation = ++state.previewGeneration;
        syncViewMode();
        if (mode === '2d') {
            state.previewLoading = false;
            state.preview?.stop();
            canvas.focus({ preventScroll: true }); scheduleDraw();
            return;
        }
        state.previewError = false;
        try {
            if (!window.TrackEditorScene || !window.TrackEditorPreview) throw new Error('The 3D preview could not be loaded. Reopen or re-download the editor.');
            if (!state.preview) state.preview = new window.TrackEditorPreview.Preview($('preview-canvas'), { onStatus: previewStatus });
            if (!state.preview.available) {
                previewMessage(state.preview.status.message, true);
                return;
            }
            if (state.previewDirty || !state.previewAssets) {
                state.previewLoading = true; syncViewMode();
                previewMessage('Loading original 3D models…');
                const files = state.files;
                if (!state.previewAssetsPromise) {
                    state.previewAssetsPromise = window.TrackEditorResources.load3D(files, state.resources.palette)
                        .then(assets => { if (state.files === files) state.previewAssets = assets; return assets; })
                        .catch(error => { if (state.files === files) state.previewAssetsPromise = null; throw error; });
                }
                const assets = await state.previewAssetsPromise;
                if (generation !== state.previewGeneration) return;
                previewMessage('Building the 3D track…');
                await new Promise(resolve => requestAnimationFrame(resolve));
                if (generation !== state.previewGeneration) return;
                const scene = window.TrackEditorScene.buildScene(state.doc, assets);
                state.preview.setScene(scene, { resetCamera: state.previewReset });
                state.previewDirty = false;
            }
            if (state.previewReset) { state.preview.resetCamera(); state.previewReset = false; }
            state.previewLoading = false; syncViewMode();
            if (!document.querySelector('dialog[open]')) {
                state.preview.start();
                $('preview-canvas').focus({ preventScroll: true });
            }
            previewStatus(state.preview.status);
        } catch (error) {
            if (generation !== state.previewGeneration) return;
            state.previewError = true;
            state.preview?.stop();
            previewMessage(error.message || 'Could not build the 3D preview.', true);
        } finally {
            if (generation === state.previewGeneration) { state.previewLoading = false; syncViewMode(); }
        }
    }
    function refreshPreview() {
        state.previewDirty = true;
        if (state.viewMode === '3d') setViewMode('3d');
    }
    function editableTarget(target) { return target && /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName); }
    function signature() {
        if (!state.doc) return '';
        return JSON.stringify([state.doc.width, state.doc.height, Array.from(state.doc.vertices), state.doc.cells, state.doc.objects, state.doc.notes, state.doc.horizon, state.doc.customHorizon, state.doc.version]);
    }
    function renderHorizonChoices() {
        const select = $('track-horizon'), selected = state.doc?.customHorizon || '';
        select.replaceChildren();
        for (const [value, label] of model.HORIZONS.entries()) {
            const option = document.createElement('option'); option.value = String(value); option.textContent = label; select.append(option);
        }
        const choices = state.customHorizons.slice();
        const available = selected && choices.find(choice => model.asciiCaseFold(choice.filename) === model.asciiCaseFold(selected));
        if (selected && !available) choices.push({ filename: selected, label: selected.replace(/\.png$/i, ''), unavailable: true });
        if (choices.length) {
            const group = document.createElement('optgroup'); group.label = 'Custom horizons';
            for (const choice of choices) {
                const option = document.createElement('option'); option.value = 'custom:' + choice.filename;
                option.dataset.customHorizon = choice.filename;
                option.textContent = choice.label + (choice.unavailable ? ' (unavailable)' : ''); group.append(option);
            }
            select.append(group);
        }
        select.value = selected ? 'custom:' + (available ? available.filename : selected) : String(state.doc?.horizon || 0);
        const status = $('custom-horizon-status'), fallback = model.HORIZONS[state.doc?.horizon || 0];
        const messages = [];
        if (selected) messages.push(available ? 'Custom horizon; fallback: ' + fallback + '.' :
            selected.replace(/\.png$/i, '') + ' is unavailable in this folder. Its reference is preserved; the game uses ' + fallback + '.');
        if (state.customHorizonErrors.length) {
            const first = state.customHorizonErrors.find(error => /duplicate|conflicting/i.test(error.message)) || state.customHorizonErrors[0];
            messages.push(first.path + ': ' + first.message + (state.customHorizonErrors.length > 1 ?
                ' (' + state.customHorizonErrors.length + ' horizon files could not be loaded.)' : ''));
        }
        status.textContent = messages.join(' '); status.hidden = !messages.length;
    }
    function refreshDocument() {
        state.clipboardPreview = null; state.pineBrushPreview = null;
        if (!state.doc) return;
        state.dirty = signature() !== state.saved;
        $('document-name').textContent = state.name + (state.dirty ? ' •' : '');
        $('document-state').textContent = state.dirty ? 'Unsaved changes · .cstrk' : '.cstrk · ' + (state.folder ? 'Saving to ' + state.folder.name : 'Save downloads to your device');
        $('map-size').textContent = state.doc.width + ' × ' + state.doc.height;
        $('minimap-caption').textContent = state.doc.width + ' × ' + state.doc.height + ' tiles';
        $('object-count').textContent = state.doc.objects.length + (state.doc.objects.length === 1 ? ' element' : ' elements');
        renderHorizonChoices();
        $('notes-count').textContent = state.doc.notes.length + ' / 8000';
        $('undo').disabled = !state.doc.canUndo;
        $('redo').disabled = !state.doc.canRedo;
        updateClipboardControls();
        refreshPreview();
        scheduleDraw();
    }
    function setDocument(doc, name, clean = true) {
        finishDrag(true); finishNavigatorDrag();
        state.selection = null;
        state.doc = doc;
        state.previewReset = true;
        state.name = name || 'Untitled';
        state.saved = clean ? signature() : '';
        state.cursor = { x: 0, y: 0 };
        state.hover = null;
        refreshDocument();
        fitMap();
    }
    function canDiscard() { return !state.dirty || window.confirm('Discard the unsaved changes to ' + state.name + '?'); }
    function setSidebarCollapsed(collapsed) {
        finishDrag(); finishNavigatorDrag();
        const sidebar = $('editor-sidebar'), toggle = $('sidebar-toggle');
        if (collapsed && sidebar.contains(document.activeElement)) toggle.focus();
        state.sidebarCollapsed = collapsed;
        state.hover = null;
        document.body.classList.toggle('sidebar-collapsed', collapsed);
        sidebar.inert = collapsed;
        sidebar.setAttribute('aria-hidden', String(collapsed));
        toggle.setAttribute('aria-expanded', String(!collapsed));
        const label = collapsed ? 'Show tools' : 'Hide tools';
        $('sidebar-toggle-label').textContent = label;
        toggle.setAttribute('aria-label', label);
        toggle.title = label;
        // Keep the current zoom and map center as the canvas gains or loses space.
        requestAnimationFrame(resizeCanvas);
    }
    function showPanel(panel) {
        state.panel = panel;
        $('terrain-panel').hidden = panel !== 'terrain';
        $('track-panel').hidden = panel !== 'track';
        document.querySelectorAll('[data-editor-panel]').forEach(button => {
            const active = button.dataset.editorPanel === panel;
            button.setAttribute('aria-selected', String(active));
            button.tabIndex = active ? 0 : -1;
        });
    }
    function selectPanel(panel) { updateTool(panel === 'terrain' ? state.terrainTool : 'place'); }
    function updateTool(tool) {
        if (tool === 'paste' && !state.clipboard?.objects.length) return;
        finishDrag();
        state.tool = tool;
        if (['paint', 'raise', 'lower', 'level', 'water-corner'].includes(tool)) {
            state.terrainTool = tool;
            showPanel('terrain');
        } else if (['place', 'erase', 'select', 'paste'].includes(tool)) showPanel('track');
        document.querySelectorAll('[data-tool]').forEach(b => b.setAttribute('aria-pressed', String(b.dataset.tool === tool)));
        updateCanvasCursor();
        const lowerPainting = tool === 'paint' && state.lowerSurface !== null;
        const lowerMaterial = lowerPainting ? model.TERRAIN_SURFACES[state.lowerSurface].toLowerCase() : '';
        const labels = { place: 'Build track', erase: 'Remove track', pan: 'Pan view', select: 'Select track area', paste: 'Paste track area', paint: lowerPainting ? 'Lower ' + lowerMaterial + ' surface' : 'Paint terrain', raise: state.raiseLowerSize === 1 ? 'Raise terrain corner' : 'Raise terrain', lower: state.raiseLowerSize === 1 ? 'Lower terrain corner' : 'Lower terrain', level: 'Level terrain', 'water-corner': 'Mixed surface corner' };
        $('canvas-mode').textContent = labels[tool].toUpperCase() + ' · 2D';
        const glyphs = { place: 'build', erase: 'erase', pan: 'hand', select: 'select', paste: 'paste', paint: lowerPainting ? 'lower-' + lowerMaterial : 'paint', raise: 'raise', lower: 'lower', level: 'level', 'water-corner': 'shore' };
        document.querySelector('.canvas-tool-indicator use').setAttribute('href', '#i-' + glyphs[tool]);
        syncVisualControls();
        updateClipboardControls();
        scheduleDraw();
    }
    function updateClipboardControls() {
        const hasSelection = Boolean(state.selection?.objects.length);
        const hasClipboard = Boolean(state.clipboard?.objects.length);
        $('copy-selection').disabled = !hasSelection;
        $('cut-selection').disabled = !hasSelection;
        $('paste-selection').disabled = !hasClipboard;
        $('flip-selection-horizontal').disabled = !hasClipboard;
        $('flip-selection-vertical').disabled = !hasClipboard;
    }
    function selectionAt(first, last) {
        const clampX = x => Math.max(0, Math.min(state.doc.width - 1, x));
        const clampY = y => Math.max(0, Math.min(state.doc.height - 1, y));
        const x1 = clampX(first.x), y1 = clampY(first.y), x2 = clampX(last.x), y2 = clampY(last.y);
        return state.doc.selection({ x: Math.min(x1, x2), y: Math.min(y1, y2), width: Math.abs(x2 - x1) + 1, height: Math.abs(y2 - y1) + 1 });
    }
    function updateAreaSelection(point) {
        state.selection = selectionAt(state.drag.anchor, point);
        updateClipboardControls();
        scheduleDraw();
    }
    function describeSelection() {
        const selection = state.selection;
        if (!selection) return;
        const count = selection.objects.length;
        message('Selected ' + count + (count === 1 ? ' element' : ' elements') + ' · ' + selection.width + ' × ' + selection.height + ' tiles. ' + (count ? 'Choose Copy or Cut.' : 'Drag over track elements to copy them.'));
    }
    function copySelection(cut = false) {
        if (!state.ready || state.loading || !state.selection) return;
        finishDrag();
        try {
            const clipboard = cut ? state.doc.cutRegion(state.selection) : state.doc.copyRegion(state.selection);
            if (!clipboard.objects.length) return;
            state.clipboard = clipboard;
            if (cut) state.selection = null;
            refreshDocument();
            const count = clipboard.objects.length;
            message((cut ? 'Cut ' : 'Copied ') + count + (count === 1 ? ' element' : ' elements') + '. Choose Paste, then click the track to place the block.');
        } catch (error) { message(error.message, true); }
    }
    function startPaste() {
        if (!state.ready || state.loading || !state.clipboard?.objects.length) return;
        updateTool('paste');
        message('Move the copied block over the track, then click to paste. Q/E rotates the whole block; the flip buttons mirror it. Escape cancels.');
    }
    function flipSelection(axis) {
        if (!state.ready || state.loading || !state.clipboard?.objects.length) return;
        finishDrag();
        try {
            state.clipboard = model.flipClipboard(state.clipboard, axis);
            message('Copied block flipped ' + (axis === 'horizontal' ? 'horizontally' : 'vertically') + '.');
            updateClipboardControls(); scheduleDraw();
        } catch (error) { message(error.message, true); }
    }
    function pasteAt(point) {
        if (!state.clipboard?.objects.length) return;
        try {
            const objects = state.doc.pasteRegion(state.clipboard, point.x, point.y);
            state.selection = null;
            refreshDocument();
            message('Pasted ' + objects.length + (objects.length === 1 ? ' element' : ' elements') + '. Click elsewhere to paste again, or press Escape to stop.');
        } catch (error) { message(error.message, true); }
    }
    function historyEdit(redo = false) {
        finishDrag();
        state.selection = null;
        if (redo) state.doc.redo(); else state.doc.undo();
        refreshDocument();
        message(redo ? 'Redid the last edit.' : 'Undid the last edit.');
    }
    function rotate(amount) {
        if (state.tool === 'paste') {
            if (!state.clipboard?.objects.length) return;
            finishDrag();
            try {
                state.clipboard = model.rotateClipboard(state.clipboard, amount);
                message('Copied block rotated ' + (amount > 0 ? 'clockwise' : 'counterclockwise') + '.');
                scheduleDraw();
            } catch (error) { message(error.message, true); }
            return;
        }
        if (state.tool === 'paint' && state.lowerSurface !== null) return;
        if (state.tool === 'water-corner') setShoreDirection((state.shoreDirection + amount + 4) % 4);
        else setDirection((state.rotation + amount + 4) % 4);
    }
    function setShoreDirection(direction) {
        if (!state.ready) return;
        finishDrag();
        state.shoreDirection = direction;
        updateTool('water-corner');
    }
    function setDirection(direction) {
        if (!state.ready) return;
        state.rotation = direction;
        renderPalette();
    }
    function catalogEntry(id) { return model.catalog.find(p => p.id === id); }
    function groupEntries() {
        return model.library.filter(p => Number(p.group) === Number(state.group));
    }
    function renderPalette() {
        const container = $('piece-palette');
        container.replaceChildren();
        const entries = groupEntries();
        const roadSurface = Number($('road-surface').value);
        if (!state.selected || !state.selected.surfaces.includes(roadSurface) || !entries.some(p => p.key === state.selected.key)) state.selected = entries.find(p => p.surfaces.includes(roadSurface)) || null;
        for (const piece of entries) {
            const variant = model.pieceVariant(piece, state.rotation);
            const footprint = model.rotatedFootprint(variant.piece, variant.rotation);
            const button = document.createElement('button');
            button.type = 'button'; button.className = 'piece-button';
            button.disabled = !piece.surfaces.includes(roadSurface);
            button.title = piece.name + (button.disabled ? ' — unavailable on ' + model.SURFACES[roadSurface] : ' · ' + footprint.width + ' × ' + footprint.height);
            button.setAttribute('aria-label', button.title);
            button.dataset.pieceKey = piece.key;
            button.setAttribute('aria-pressed', String(state.selected && piece.key === state.selected.key));
            const thumb = document.createElement('canvas'); thumb.width = 64; thumb.height = 64;
            const t = thumb.getContext('2d');
            t.fillStyle = '#365333'; t.fillRect(0, 0, 64, 64);
            drawPiece(t, variant.piece, 0, 0, 64, 64, roadSurface, variant.rotation, true);
            const label = document.createElement('span'); label.textContent = piece.name;
            button.append(thumb, label);
            button.addEventListener('click', () => { state.selected = piece; updateTool('place'); renderPalette(); });
            container.append(button);
        }
        $('active-group-name').textContent = groupLabels[state.group] || 'Track pieces';
        $('palette-count').textContent = entries.length + ' pieces';
        renderSelection();
        syncVisualControls();
        scheduleDraw();
    }
    function buildGroups() {
        $('piece-group').replaceChildren();
        $('piece-groups').replaceChildren();
        for (const group of model.groups) {
            // Dirt and ice are surface choices rather than separate palettes.
            if (group.id === 2 || group.id === 3) continue;
            const name = group.name.replace(/^F\d+\s*[·:—-]?\s*/, '');
            const option = document.createElement('option');
            option.value = group.id; option.textContent = 'F' + group.id + ' · ' + name;
            $('piece-group').append(option);
            const button = document.createElement('button');
            button.type = 'button'; button.className = 'group-choice'; button.dataset.group = group.id;
            button.title = name + ' (F' + group.id + ')'; button.setAttribute('aria-label', button.title);
            const label = document.createElement('span'); label.className = 'group-label'; label.textContent = groupLabels[group.id] || name;
            const key = document.createElement('kbd'); key.textContent = 'F' + group.id;
            button.append(makeIcon(groupIcons[group.id] || 'road'), label, key);
            button.addEventListener('click', () => {
                $('piece-group').value = String(group.id);
                $('piece-group').dispatchEvent(new Event('change', { bubbles: true }));
            });
            $('piece-groups').append(button);
        }
        state.group = Number($('piece-group').value) || 1;
        renderPalette();
    }

    async function rememberFolder(value) {
        if (!window.indexedDB) return null;
        return new Promise((resolve, reject) => {
            const open = indexedDB.open('chocolate-stunts-editor', 1);
            open.onupgradeneeded = () => open.result.createObjectStore('folders');
            open.onerror = () => reject(open.error);
            open.onsuccess = () => {
                const database = open.result;
                const tx = database.transaction('folders', value ? 'readwrite' : 'readonly');
                const store = tx.objectStore('folders');
                const request = value ? store.put(value, 'game') : store.get('game');
                let result = null;
                request.onsuccess = () => { result = request.result; };
                tx.oncomplete = () => { database.close(); resolve(value || result); };
                tx.onerror = () => { database.close(); reject(tx.error); };
            };
        });
    }
    function enableFallback() {
        $('choose-folder').hidden = true;
        $('fallback-folder').hidden = false;
        $('folder-fallback-help').hidden = true;
        folderMessage('Select your game folder. Tracks will be saved as downloads.');
    }
    async function loadFolder(files, directory, name, horizonWarnings = []) {
        if (state.loading) return;
        state.loading = true;
        $('choose-folder').disabled = true; $('restore-folder').disabled = true; $('folder-input').disabled = true;
        folderMessage('Reading original track editor resources…');
        try {
            const normalized = new Map(), diskNames = new Map();
            for (const [filename, value] of files) {
                // Optional horizon artwork is validated independently so an
                // ambiguous or corrupt image cannot disable ordinary editing.
                if (/^horizons\//i.test(filename)) continue;
                const lower = model.asciiCaseFold(filename);
                if (normalized.has(lower)) throw new Error('The selected folder contains conflicting names: ' + filename + '.');
                normalized.set(lower, value); diskNames.set(lower, filename);
            }
            if (!normalized.has('main.res') && !normalized.has('main.pre')) throw new Error('Choose the game folder containing MAIN.RES or MAIN.PRE.');
            const [resources, custom] = await Promise.all([window.TrackEditorResources.load(normalized),
                window.TrackEditorResources.loadCustomHorizons(files, { validateFilename: model.validateCustomHorizonFilename,
                    bundled: horizonWarnings.length ? [] : window.TrackEditorResources.BUNDLED_HORIZONS })]);
            state.customHorizons = custom.horizons; state.customHorizonErrors = horizonWarnings.concat(custom.errors);
            state.resources = resources; state.files = normalized; state.diskNames = diskNames; state.folder = directory;
            state.previewAssets = null; state.previewAssetsPromise = null; state.previewDirty = true;
            state.iconCache.clear(); state.ready = true;
            $('view-2d').disabled = false; $('view-3d').disabled = false;
            $('editor-controls').disabled = false;
            $('folder-button-label').textContent = name;
            $('folder-button').title = 'Change Stunts folder (' + (directory ? 'direct saving' : 'read-only selection') + ')';
            $('canvas-empty').hidden = true;
            $('folder-dialog').close();
            if (!state.doc) setDocument(new model.Document(90, 90), 'Untitled');
            buildGroups();
            refreshDocument();
            message('Ready. ' + (directory ? 'Tracks save directly to ' + name + '.' : 'Tracks save as downloads.'));
            canvas.focus({ preventScroll: true });
            if (directory) {
                state.remembered = directory;
                try { await rememberFolder(directory); } catch (_) { /* Storage is optional. */ }
            }
        } catch (error) {
            folderMessage(error.message);
        } finally {
            state.loading = false;
            $('choose-folder').disabled = false; $('restore-folder').disabled = false; $('folder-input').disabled = false;
        }
    }
    async function directoryFiles(directory) {
        const files = new Map(), horizonErrors = [];
        let horizonDirectory = '', conflictingHorizons = false;
        for await (const entry of directory.values()) {
            if (entry.kind === 'file') files.set(entry.name, await entry.getFile());
            else if (entry.kind === 'directory' && model.asciiCaseFold(entry.name) === 'horizons') {
                if (horizonDirectory) {
                    conflictingHorizons = true;
                    horizonErrors.push({ path: 'horizons', message: 'Conflicting horizon folders: ' + horizonDirectory + ' and ' + entry.name + '.' });
                } else horizonDirectory = entry.name;
                try {
                    for await (const image of entry.values()) if (image.kind === 'file' && /\.png$/i.test(image.name)) {
                        const filename = entry.name + '/' + image.name;
                        try { files.set(filename, await image.getFile()); }
                        catch (error) { horizonErrors.push({ path: filename, message: error.message || 'Cannot read horizon image.' }); }
                    }
                } catch (error) { horizonErrors.push({ path: entry.name, message: error.message || 'Cannot read horizon folder.' }); }
            }
        }
        if (conflictingHorizons) for (const filename of files.keys()) if (/^horizons\//i.test(filename)) files.delete(filename);
        return { files, horizonErrors };
    }
    async function chooseFolder() {
        if (!window.showDirectoryPicker) { enableFallback(); $('folder-input').click(); return; }
        try {
            const directory = await window.showDirectoryPicker({ mode: 'readwrite', id: 'chocolate-stunts' });
            const { files, horizonErrors } = await directoryFiles(directory);
            await loadFolder(files, directory, directory.name, horizonErrors);
        } catch (error) {
            if (error.name === 'AbortError') folderMessage('Folder selection cancelled. Choose a Stunts folder to begin.');
            else { folderMessage(error.message + ' You can also use read-only folder selection.'); $('folder-fallback-help').open = true; }
        }
    }
    async function reconnectFolder() {
        if (!state.remembered) return;
        try {
            if (await state.remembered.requestPermission({ mode: 'readwrite' }) !== 'granted') throw new Error('Folder access was not granted.');
            const { files, horizonErrors } = await directoryFiles(state.remembered);
            await loadFolder(files, state.remembered, state.remembered.name, horizonErrors);
        } catch (error) { folderMessage(error.message); }
    }
    function showTrackOpenError(detail) {
        message('Could not open track: ' + detail, true);
        $('track-open-error').textContent = detail;
        showDialog('track-open-error-dialog');
    }
    async function loadTrack(file) {
        if (!state.ready || !file) return;
        const extension = /\.(cstrk|trk)$/i.exec(file.name);
        if (!extension) { showTrackOpenError('Choose a .cstrk or .trk track.'); return; }
        if (file.size > maximumTrackBytes) { showTrackOpenError('This track is larger than the maximum supported file size.'); return; }
        if (!canDiscard()) return;
        try {
            const legacy = extension[1].toLowerCase() === 'trk';
            const bytes = new Uint8Array(await file.arrayBuffer());
            const doc = legacy ? model.decodeTrk(bytes) : model.decodeCstrk(bytes);
            if (doc.version > model.VERSION) window.alert('This track uses .cstrk v' + doc.version + ', which is newer than this editor (v' + model.VERSION + '). The track will be opened, but correct behavior is not guaranteed.');
            setDocument(doc, file.name.slice(0, extension.index), !legacy);
            message(legacy ? 'Imported ' + file.name + '. Save as .cstrk.' : 'Opened ' + file.name + '.');
        } catch (error) { showTrackOpenError(error.message); }
    }
    function openSave() {
        if (!state.ready) return;
        $('save-name').value = state.name;
        $('save-destination').textContent = state.folder ? 'Save in your selected Stunts folder: ' + state.folder.name + '.' : 'Your browser will download the .cstrk file.';
        $('save-error').textContent = '';
        showDialog('save-dialog');
        $('save-name').select();
    }
    async function saveTrack(event) {
        event.preventDefault();
        if (!state.ready || state.loading) return;
        const name = $('save-name').value.trim();
        if (!name || name.length > maximumTrackNameLength || /[^\x21-\x7e]|[/\\:*?"<>|.]/.test(name)) { $('save-error').textContent = 'Use 1–' + maximumTrackNameLength + ' ASCII characters without spaces, dots, or reserved characters.'; return; }
        const filename = name + '.cstrk';
        $('confirm-save').disabled = true;
        try {
            const bytes = model.encodeCstrk(state.doc);
            if (state.folder) {
                const existingName = state.diskNames.get(filename.toLowerCase());
                if (existingName && (!state.saved || name.toLowerCase() !== state.name.toLowerCase()) &&
                    !window.confirm('Replace ' + existingName + ' in ' + state.folder.name + '?')) return;
                const handle = await state.folder.getFileHandle(existingName || filename, { create: true });
                const writer = await handle.createWritable();
                try { await writer.write(bytes); await writer.close(); }
                catch (error) { try { await writer.abort(); } catch (_) {} throw error; }
                state.diskNames.set(filename.toLowerCase(), existingName || filename);
            } else {
                const blob = new Blob([bytes], { type: 'application/octet-stream' });
                const url = URL.createObjectURL(blob), link = document.createElement('a');
                link.href = url; link.download = filename; document.body.append(link); link.click(); link.remove();
                window.setTimeout(() => URL.revokeObjectURL(url), 10000);
            }
            state.name = name; state.saved = signature(); refreshDocument(); closeDialog('save-dialog');
            message(state.folder ? 'Saved ' + filename + ' to ' + state.folder.name + '.' : 'Downloaded ' + filename + '.');
        } catch (error) { $('save-error').textContent = 'Track was not saved: ' + error.message; }
        finally { $('confirm-save').disabled = false; }
    }

    function terrainPaletteRgb(index) {
        const palette = state.resources?.palette;
        if (!palette) return terrainPaletteFallbacks[index];
        const offset = index * paletteChannels;
        return palette.subarray(offset, offset + paletteChannels);
    }
    function terrainPaletteColor(index) { return 'rgb(' + terrainPaletteRgb(index).join(' ') + ')'; }
    function terrainColor(surface, level) {
        if (surface === 1) return 'hsl(192 39% ' + (58 + level * 3) + '%)';
        if (surface === 2) return 'hsl(31 34% ' + (35 + level * 4) + '%)';
        if (surface === 3) return 'hsl(204 48% ' + (34 + level * 3) + '%)';
        const ground = terrainPaletteRgb(terrainGrassPalette.ground), raised = terrainPaletteRgb(terrainGrassPalette.raised);
        const fraction = Math.max(0, Math.min(terrainMaximumLevel, level)) / terrainMaximumLevel;
        const channels = Array.from(ground, (value, channel) => Math.round(value + (raised[channel] - value) * fraction));
        return 'rgb(' + channels.join(' ') + ')';
    }
    function drawTerrain(c, doc, x, y, left, top, size, showHeight = false) {
        const h = doc.tileHeights(x, y), cell = doc.cells[y * doc.width + x];
        const display = model.terrainDisplayLayers(h);
        const path = (points, close = false) => {
            c.moveTo(left + points[0][0] * size, top + points[0][1] * size);
            for (const point of points.slice(1)) c.lineTo(left + point[0] * size, top + point[1] * size);
            if (close) c.closePath();
        };
        const drawSurface = surface => {
            c.fillStyle = terrainColor(surface, display.baseLevel); c.fillRect(left, top, size + .4, size + .4);
            for (const layer of display.layers) {
                c.beginPath();
                for (const polygon of layer.polygons) path(polygon, true);
                c.fillStyle = terrainColor(surface, Math.ceil(layer.level)); c.fill();
            }
        };
        drawSurface(cell.surface);
        if (cell.halfWaterCorner) {
            const corners = [[0, 0], [1, 0], [1, 1], [0, 1]], corner = cell.halfWaterCorner - 1;
            c.save(); c.beginPath();
            path([corners[corner], corners[(corner + 1) % corners.length], corners[(corner + corners.length - 1) % corners.length]], true);
            c.clip(); drawSurface(cell.cornerSurface ?? model.DEFAULT_CORNER_SURFACE); c.restore();
        }
        if (size >= terrainContourMinimumSize && display.layers.length) {
            c.strokeStyle = terrainPaletteColor(terrainGrassPalette.contour);
            c.lineWidth = Math.max(1, size / terrainContourReferenceSize); c.beginPath();
            for (const layer of display.layers) for (const contour of layer.contours) path(contour);
            c.stroke();
        }
        if (cell.halfWaterCorner) {
            c.save(); c.translate(left + size / 2, top + size / 2); c.rotate((cell.halfWaterCorner - 1) * Math.PI / 2);
            const cornerSurface = cell.cornerSurface ?? model.DEFAULT_CORNER_SURFACE;
            c.strokeStyle = cornerSurface === model.DEFAULT_CORNER_SURFACE ? '#94cfdb99' : '#d6e5c899'; c.lineWidth = Math.max(1, size / 32); c.beginPath(); c.moveTo(size / 2, -size / 2); c.lineTo(-size / 2, size / 2); c.stroke(); c.restore();
        }
        if (showHeight && size >= 36) {
            c.fillStyle = '#eff6dbbd'; c.font = (2 * Math.max(8, Math.min(12, size * .29))) + 'px ui-monospace, monospace'; c.textAlign = 'center'; c.textBaseline = 'middle';
            c.fillText(h.every(v => v === h[0]) ? String(h[0]) : Math.min(...h) + '–' + Math.max(...h), left + size / 2, top + size / 2);
        }
    }
    function originalIcon(id, surface, lowerSurface, tunnelSlalom, rollRamp, pineCount, column = 0, row = 0) {
        if (!state.resources || !state.resources.palette) return null;
        const location = pineCount ? ':' + column + ':' + row : '';
        const cacheKey = id + ':' + surface + ':' + lowerSurface + ':' + tunnelSlalom + ':' + rollRamp + ':' + pineCount + location;
        if (state.iconCache.has(cacheKey)) return state.iconCache.get(cacheKey);
        const source = state.resources.icons.get(id);
        if (!source && !model.isCropField(id) && !model.isCheckpoint(id)) return null;
        const bitmap = window.TrackEditorResources.composePieceTileBitmap(state.resources.icons, id, tunnelSlalom, rollRamp, pineCount, column, row);
        const icon = document.createElement('canvas'); icon.width = bitmap.width; icon.height = bitmap.height;
        const context = icon.getContext('2d'), image = context.createImageData(bitmap.width, bitmap.height), palette = state.resources.palette;
        image.data.set(window.TrackEditorResources.tintTileBitmap(bitmap, palette, surface, lowerSurface, id));
        context.putImageData(image, 0, 0); state.iconCache.set(cacheKey, icon); return icon;
    }
    function drawPiece(c, piece, left, top, width, height, surface, rotation, thumbnail = false, lowerSurface = piece.lowerSurface ?? 0) {
        if (piece.decoration) surface = 0;
        const display = model.pieceDisplayVariant(piece, rotation);
        const icon = originalIcon(display.piece.id, surface, lowerSurface, piece.tunnelSlalom ?? 0, piece.rollRamp ?? 0, piece.pineCount ?? 0, piece.x ?? 0, piece.y ?? 0);
        c.save(); c.translate(left + width / 2, top + height / 2); c.rotate(display.rotation * Math.PI / 2);
        if (icon) {
            c.imageSmoothingEnabled = false;
            const rotated = display.rotation % 2, w = rotated ? height : width, h = rotated ? width : height;
            c.drawImage(icon, -w / 2, -h / 2, w, h);
        } else {
            // Only used while artwork is not loaded; the editor remains locked then.
            const s = Math.min(width, height); c.scale(s / 32, s / 32);
            c.lineCap = 'butt'; c.lineJoin = 'round'; c.lineWidth = 12;
            const road = surface === 1 ? '#c69b6a' : surface === 2 ? '#bbdfeb' : '#9da49d';
            c.strokeStyle = '#303c30'; c.beginPath(); c.moveTo(0, -16); c.lineTo(0, 16); c.stroke();
            c.strokeStyle = road; c.lineWidth = 9; c.beginPath();
            if (piece.decoration) { c.fillStyle = '#e2c8a3'; c.fillRect(-8, -8, 16, 16); }
            else if (/turn|corner/i.test(piece.name)) { c.moveTo(0, -16); c.quadraticCurveTo(0, 0, 16, 0); }
            else if (/chicane/i.test(piece.name)) { c.moveTo(0, -16); c.bezierCurveTo(-16, -6, 16, 6, 0, 16); }
            else { c.moveTo(0, -16); c.lineTo(0, 16); }
            c.stroke();
            if (!piece.decoration) { c.strokeStyle = '#eee7b1'; c.lineWidth = .7; c.setLineDash([3, 3]); c.stroke(); }
        }
        c.restore();
    }
    function scheduleDraw() { if (state.viewMode === '2d' && !state.frame) state.frame = requestAnimationFrame(draw); }
    function draw() {
        state.frame = 0;
        if (state.viewMode !== '2d') return;
        const ratio = window.devicePixelRatio || 1;
        if (canvas.width !== Math.round(view.width * ratio) || canvas.height !== Math.round(view.height * ratio)) {
            canvas.width = Math.round(view.width * ratio); canvas.height = Math.round(view.height * ratio);
        }
        ctx.setTransform(ratio, 0, 0, ratio, 0, 0); ctx.fillStyle = '#171c22'; ctx.fillRect(0, 0, view.width, view.height);
        const doc = state.doc, size = baseTile * view.zoom;
        if (!doc) {
            ctx.strokeStyle = '#8ca3b214'; ctx.lineWidth = 1;
            for (let x = view.x % size; x < view.width; x += size) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, view.height); ctx.stroke(); }
            for (let y = view.y % size; y < view.height; y += size) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(view.width, y); ctx.stroke(); }
            return;
        }
        const x0 = Math.max(0, Math.floor(-view.x / size)), y0 = Math.max(0, Math.floor(-view.y / size));
        const x1 = Math.min(doc.width, Math.ceil((view.width - view.x) / size)), y1 = Math.min(doc.height, Math.ceil((view.height - view.y) / size));
        for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) drawTerrain(ctx, doc, x, y, view.x + x * size, view.y + y * size, size, $('show-heights').checked);
        for (const object of doc.objects) {
            if (object.x + object.width < x0 || object.y + object.height < y0 || object.x > x1 || object.y > y1) continue;
            drawTrackObject(object, size);
        }
        if ($('show-grid').checked && size >= 7) {
            ctx.strokeStyle = '#13210f58'; ctx.lineWidth = 1;
            for (let x = x0; x <= x1; x++) { const px = Math.round(view.x + x * size) + .5; ctx.beginPath(); ctx.moveTo(px, view.y + y0 * size); ctx.lineTo(px, view.y + y1 * size); ctx.stroke(); }
            for (let y = y0; y <= y1; y++) { const py = Math.round(view.y + y * size) + .5; ctx.beginPath(); ctx.moveTo(view.x + x0 * size, py); ctx.lineTo(view.x + x1 * size, py); ctx.stroke(); }
        }
        ctx.strokeStyle = '#a5b58b99'; ctx.lineWidth = 1; ctx.strokeRect(view.x - .5, view.y - .5, doc.width * size + 1, doc.height * size + 1);
        if (state.selection) drawAreaSelection(size);
        if (state.hover && state.tool !== 'pan' && !state.drag?.panning) drawCursor(size);
        if (size >= 20) drawCoordinates(size, x0, y0, x1, y1);
        drawMinimap();
    }
    function drawCoordinates(size, x0, y0, x1, y1) {
        ctx.fillStyle = '#d1dfb69c'; ctx.font = '18px ui-monospace, monospace'; ctx.textAlign = 'center'; ctx.textBaseline = 'top';
        const top = Math.max(3, view.y - 26);
        for (let x = x0; x < x1; x++) if (x % 5 === 0) ctx.fillText(x + 1, view.x + (x + .5) * size, top);
        ctx.textAlign = 'left'; ctx.textBaseline = 'middle';
        const left = Math.max(3, view.x - 32);
        for (let y = y0; y < y1; y++) if (y % 5 === 0) ctx.fillText(y + 1, left, view.y + (y + .5) * size);
    }
    function drawTrackObject(object, size) {
        const left = view.x + object.x * size, top = view.y + object.y * size;
        if (left + object.width * size < 0 || top + object.height * size < 0 || left > view.width || top > view.height) return;
        const piece = catalogEntry(object.id);
        if (piece) drawPiece(ctx, { ...piece, x: object.x, y: object.y, tunnelSlalom: object.tunnelSlalom ?? 0, rollRamp: object.rollRamp ?? 0, pineCount: object.pineCount ?? 0 }, left, top, object.width * size, object.height * size, object.surface, object.rotation, false, object.lowerSurface ?? 0);
    }
    function drawAreaSelection(size) {
        const area = state.selection, left = view.x + area.x * size, top = view.y + area.y * size;
        ctx.save();
        ctx.fillStyle = '#9dcbe62b'; ctx.strokeStyle = '#b6e1ff'; ctx.lineWidth = 2;
        ctx.fillRect(left, top, area.width * size, area.height * size);
        ctx.setLineDash([6, 4]);
        ctx.strokeRect(left + 1, top + 1, area.width * size - 2, area.height * size - 2);
        ctx.restore();
    }
    function drawPastePreview(size) {
        if (!state.clipboard?.objects.length) return;
        const h = state.hover, clipboard = state.clipboard;
        let preview = state.clipboardPreview;
        if (!preview || preview.doc !== state.doc || preview.clipboard !== clipboard || preview.x !== h.x || preview.y !== h.y) {
            let valid = true, objects;
            try { objects = state.doc.pastePreview(clipboard, h.x, h.y); }
            catch (_) { valid = false; objects = clipboard.objects.map(object => ({ ...object, x: object.x + h.x, y: object.y + h.y })); }
            preview = { doc: state.doc, clipboard, x: h.x, y: h.y, valid, objects };
            state.clipboardPreview = preview;
        }
        const { valid, objects } = preview;
        const left = view.x + h.x * size, top = view.y + h.y * size;
        ctx.save();
        ctx.fillStyle = valid ? '#e6d69f22' : '#f080703b'; ctx.strokeStyle = valid ? '#ffdf8b' : '#ff9c80'; ctx.lineWidth = 2;
        ctx.fillRect(left, top, clipboard.width * size, clipboard.height * size);
        ctx.globalAlpha = .65;
        for (const object of objects) drawTrackObject(object, size);
        ctx.globalAlpha = 1;
        ctx.strokeRect(left + 1, top + 1, clipboard.width * size - 2, clipboard.height * size - 2);
        ctx.restore();
    }
    function pineBrushPlan(point) {
        let preview = state.pineBrushPreview;
        const count = state.selected.pineCount;
        if (!preview || preview.doc !== state.doc || preview.x !== point.x || preview.y !== point.y ||
            preview.size !== state.pineSize || preview.count !== count || preview.rotation !== state.rotation) {
            let objects = [], error = false;
            try { objects = state.doc.pineBrushPreview(point.x, point.y, state.pineSize, count, state.rotation); }
            catch (_) { error = true; }
            preview = { doc: state.doc, x: point.x, y: point.y, size: state.pineSize, count, rotation: state.rotation, objects, error };
            state.pineBrushPreview = preview;
        }
        return preview;
    }
    function drawCursor(size) {
        const h = state.hover, doc = state.doc;
        if (state.tool === 'select') return;
        if (state.tool === 'paste') { drawPastePreview(size); return; }
        if (h.x < 0 || h.y < 0 || h.x >= doc.width || h.y >= doc.height) return;
        let width = 1, height = 1, valid = true, preview = null, pinePreview = null;
        const variant = state.selected && model.pieceVariant(state.selected, state.rotation);
        if (state.tool === 'place' && state.selected?.pineCount) {
            pinePreview = pineBrushPlan(h);
            width = Math.min(state.pineSize, doc.width - h.x); height = Math.min(state.pineSize, doc.height - h.y);
            valid = !pinePreview.error && pinePreview.objects.length > 0;
        } else if (state.tool === 'place' && state.selected) {
            try { preview = doc.placement(variant.piece.id, h.x, h.y, Number($('road-surface').value), variant.rotation, state.selected.lowerSurface ?? 0, state.selected.tunnelSlalom ?? 0, state.selected.rollRamp ?? 0, state.selected.pineCount ?? 0); width = preview.width; height = preview.height; }
            catch (_) { valid = false; const footprint = model.rotatedFootprint(variant.piece, variant.rotation); width = footprint.width; height = footprint.height; }
        }
        if (state.tool === 'level' || (state.tool === 'paint' && state.lowerSurface === null) ||
            state.tool === 'raise' || state.tool === 'lower') {
            const brushSize = state.tool === 'level' ? state.levelSize :
                state.tool === 'paint' ? state.paintSize : state.raiseLowerSize;
            width = Math.min(brushSize, doc.width - h.x);
            height = Math.min(brushSize, doc.height - h.y);
        }
        const left = view.x + h.x * size, top = view.y + h.y * size;
        ctx.fillStyle = valid ? '#e6d69f22' : '#f080703b'; ctx.strokeStyle = valid ? '#ffdf8b' : '#ff9c80'; ctx.lineWidth = 2;
        ctx.fillRect(left, top, width * size, height * size);
        if (pinePreview) { ctx.globalAlpha = .6; for (const object of pinePreview.objects) drawTrackObject(object, size); ctx.globalAlpha = 1; }
        if (preview && variant) { ctx.globalAlpha = .6; drawPiece(ctx, variant.piece, left, top, width * size, height * size, Number($('road-surface').value), variant.rotation); ctx.globalAlpha = 1; }
        ctx.strokeRect(left + 1, top + 1, width * size - 2, height * size - 2);
        if ((state.tool === 'raise' || state.tool === 'lower') && state.raiseLowerSize === 1) {
            const cx = view.x + h.cornerX * size, cy = view.y + h.cornerY * size;
            ctx.fillStyle = '#ffde90'; ctx.beginPath(); ctx.arc(cx, cy, Math.max(3, Math.min(6, size / 7)), 0, Math.PI * 2); ctx.fill();
        }
    }
    function drawMinimap() {
        const doc = state.doc, width = minimap.width, height = minimap.height;
        mini.fillStyle = '#18231b'; mini.fillRect(0, 0, width, height);
        const scale = Math.min(width / doc.width, height / doc.height), ox = (width - doc.width * scale) / 2, oy = (height - doc.height * scale) / 2;
        for (let y = 0; y < doc.height; y++) for (let x = 0; x < doc.width; x++) {
            const h = doc.tileHeights(x, y), cell = doc.cells[y * doc.width + x];
            mini.fillStyle = terrainColor(cell.surface, (h[0] + h[1] + h[2] + h[3]) / 4); mini.fillRect(ox + x * scale, oy + y * scale, scale + .4, scale + .4);
        }
        for (const object of doc.objects) {
            mini.fillStyle = catalogEntry(object.id)?.decoration ? '#ddc895' : object.surface === 1 ? '#d6b083' : object.surface === 2 ? '#d2f0f3' : '#d7d5bf';
            for (let y = 0; y < object.height; y++) for (let x = 0; x < object.width; x++) if (object.mask & (1 << (y * object.width + x))) mini.fillRect(ox + (object.x + x) * scale, oy + (object.y + y) * scale, Math.max(1, scale), Math.max(1, scale));
        }
        const tile = baseTile * view.zoom;
        mini.strokeStyle = '#ffdd8e'; mini.lineWidth = 1.5;
        mini.strokeRect(ox - view.x / tile * scale, oy - view.y / tile * scale, view.width / tile * scale, view.height / tile * scale);
    }
    function resizeCanvas() {
        const bounds = $('canvas-container').getBoundingClientRect();
        if (view.width && view.height) {
            view.x += (bounds.width - view.width) / 2;
            view.y += (bounds.height - view.height) / 2;
        }
        view.width = bounds.width; view.height = bounds.height; scheduleDraw();
    }
    function fitMap() {
        if (!state.doc) return;
        view.zoom = Math.max(.12, Math.min(4, (view.width - 64) / (state.doc.width * baseTile), (view.height - 64) / (state.doc.height * baseTile)));
        view.x = (view.width - state.doc.width * baseTile * view.zoom) / 2;
        view.y = (view.height - state.doc.height * baseTile * view.zoom) / 2;
        updateZoom();
    }
    function updateZoom() { $('zoom-value').textContent = Math.round(view.zoom * 100) + '%'; scheduleDraw(); }
    function zoom(factor, px = view.width / 2, py = view.height / 2) {
        const old = view.zoom; view.zoom = Math.max(.12, Math.min(6, old * factor));
        view.x = px - (px - view.x) * view.zoom / old; view.y = py - (py - view.y) * view.zoom / old; updateZoom();
    }
    function pointAt(event) {
        const bounds = canvas.getBoundingClientRect(), px = event.clientX - bounds.left, py = event.clientY - bounds.top, size = baseTile * view.zoom;
        const fx = (px - view.x) / size, fy = (py - view.y) / size;
        return { x: Math.floor(fx), y: Math.floor(fy), cornerX: Math.round(fx), cornerY: Math.round(fy), px, py };
    }
    function hoverAt(point) {
        state.hover = point;
        const doc = state.doc;
        if (doc && point.x >= 0 && point.y >= 0 && point.x < doc.width && point.y < doc.height) {
            state.cursor = { x: point.x, y: point.y };
            const h = doc.tileHeights(point.x, point.y);
            $('cursor-position').textContent = (point.x + 1) + ', ' + (point.y + 1) + ' · L' + Math.min(...h) + (Math.max(...h) !== Math.min(...h) ? '–' + Math.max(...h) : '');
        } else $('cursor-position').textContent = '—';
        scheduleDraw();
    }
    function applyAt(point, tool = state.tool) {
        const doc = state.doc;
        if (!doc || point.x < 0 || point.y < 0 || point.x >= doc.width || point.y >= doc.height) return;
        const cornerTool = (tool === 'raise' || tool === 'lower') && state.raiseLowerSize === 1;
        const key = tool + ':' + (cornerTool ? point.cornerX + ':' + point.cornerY : point.x + ':' + point.y);
        if (state.drag && state.drag.visited.has(key)) return;
        if (state.drag) state.drag.visited.add(key);
        try {
            state.selection = null;
            updateClipboardControls();
            if (tool === 'place' && state.selected?.pineCount) {
                const objects = doc.placePineBrush(point.x, point.y, state.pineSize, state.selected.pineCount, state.rotation);
                if (!objects.length) message('No empty tiles with suitable terrain in this brush area.');
            } else if (tool === 'place' && state.selected) {
                const variant = model.pieceVariant(state.selected, state.rotation);
                doc.place(variant.piece.id, point.x, point.y, Number($('road-surface').value), variant.rotation, state.selected.lowerSurface ?? 0, state.selected.tunnelSlalom ?? 0, state.selected.rollRamp ?? 0, state.selected.pineCount ?? 0);
            }
            else if (tool === 'erase') doc.erase(point.x, point.y);
            else if (tool === 'raise' || tool === 'lower') {
                const delta = tool === 'raise' ? 1 : -1;
                if (state.raiseLowerSize === 1) doc.raise(point.cornerX, point.cornerY, delta);
                else doc.adjustArea(point.x, point.y, state.raiseLowerSize, delta, state.drag?.adjustedCorners);
            }
            else if (tool === 'paint' && state.lowerSurface !== null) doc.paintLowerSurface(point.x, point.y, state.lowerSurface);
            else if (tool === 'paint') doc.paintArea(point.x, point.y, state.paintSize, Number($('terrain-surface').value));
            else if (tool === 'water-corner') doc.paint(point.x, point.y, Number($('terrain-surface').value), state.shoreDirection + 1, Number($('shore-surface').value));
            else if (tool === 'level') doc.levelArea(point.x, point.y, state.levelSize, Number($('terrain-level').value), Number($('terrain-surface').value));
            state.pineBrushPreview = null;
            scheduleDraw();
        } catch (error) { message(error.message, true); }
    }
    function finishDrag(cancel = false) {
        if (!state.drag) return;
        const drag = state.drag; state.drag = null;
        if (drag.selecting) {
            if (cancel) state.selection = drag.previousSelection;
            else describeSelection();
            updateClipboardControls();
        }
        if (drag.editing) {
            if (cancel) state.doc.cancelTransaction(); else state.doc.endTransaction();
            refreshDocument();
        }
        if (canvas.hasPointerCapture(drag.id)) canvas.releasePointerCapture(drag.id);
        updateCanvasCursor();
        scheduleDraw();
    }
    function updateCanvasCursor() {
        canvas.style.cursor = state.drag?.panning || state.navigatorDrag ? 'grabbing' : state.tool === 'pan' || state.space ? 'grab' : 'crosshair';
    }
    function panFromNavigator(event) {
        const doc = state.doc, rect = minimap.getBoundingClientRect();
        const px = (event.clientX - rect.left) / rect.width * minimap.width;
        const py = (event.clientY - rect.top) / rect.height * minimap.height;
        const scale = Math.min(minimap.width / doc.width, minimap.height / doc.height);
        const ox = (minimap.width - doc.width * scale) / 2, oy = (minimap.height - doc.height * scale) / 2;
        const mapX = Math.max(0, Math.min(doc.width, (px - ox) / scale));
        const mapY = Math.max(0, Math.min(doc.height, (py - oy) / scale));
        view.x = view.width / 2 - mapX * baseTile * view.zoom;
        view.y = view.height / 2 - mapY * baseTile * view.zoom;
        scheduleDraw();
    }
    function finishNavigatorDrag() {
        if (!state.navigatorDrag) return;
        const drag = state.navigatorDrag; state.navigatorDrag = null;
        if (minimap.hasPointerCapture(drag.id)) minimap.releasePointerCapture(drag.id);
        minimap.style.cursor = 'grab';
        updateCanvasCursor();
    }
    function updateNotesCount() {
        const text = $('track-notes').value;
        const invalid = [...text].some(c => { const n = c.charCodeAt(0); return n !== 9 && n !== 10 && n !== 13 && (n < 32 || n > 126); });
        $('notes-length').textContent = text.length + ' / 8000';
        $('notes-error').textContent = invalid ? 'Use ASCII letters, numbers, punctuation, tabs, and line breaks.' : text.length > 8000 ? 'Notes may contain at most 8000 characters.' : '';
        $('apply-notes').disabled = invalid || text.length > 8000;
    }
    function checkTrack() {
        const issues = state.doc.validate(), container = $('check-results');
        let succeeded = false;
        container.replaceChildren();
        const intro = document.createElement('p');
        intro.textContent = 'Checks terrain, piece placement, surfaces, and the connected race route, including jump rules.';
        container.append(intro);
        function addResult(text, error = false) {
            const item = document.createElement('div');
            item.className = 'check-item' + (error ? ' error' : '');
            const icon = document.createElement('span');
            icon.className = 'check-result-icon';
            icon.dataset.result = error ? 'error' : 'success';
            icon.setAttribute('role', 'img');
            icon.setAttribute('aria-label', error ? 'Track check failed' : 'Track check passed');
            icon.append(makeIcon(error ? 'close' : 'tick'));
            const message = document.createElement('span');
            message.className = 'check-message';
            message.textContent = text;
            item.append(icon, message);
            container.append(item);
        }
        if (issues.length) {
            for (const issue of issues) addResult(issue, true);
        } else {
            try {
                if (!window.TrackEditorValidation || typeof window.TrackEditorValidation.validateRoute !== 'function') {
                    throw new Error('Race route validation could not be loaded. Reopen or re-download the track editor.');
                }
                const route = window.TrackEditorValidation.validateRoute(state.doc);
                if (route.status === 0) {
                    succeeded = true;
                    addResult('Track data and race route are valid. ' + route.pieces + ' route pieces across ' + state.doc.width + ' × ' + state.doc.height + ' tiles.');
                } else addResult(route.message, true);
            } catch (error) {
                addResult(error?.message || 'The race route could not be checked.', true);
            }
        }
        $('check-title').textContent = succeeded ? 'Track passed validation' : 'Track failed validation';
        showDialog('check-dialog');
    }

    function installEvents() {
        $('view-2d').addEventListener('click', () => setViewMode('2d'));
        $('view-3d').addEventListener('click', () => setViewMode('3d'));
        $('preview-reset').addEventListener('click', () => {
            state.preview?.resetCamera(); $('preview-canvas').focus({ preventScroll: true });
        });
        document.querySelectorAll('dialog').forEach(dialog => dialog.addEventListener('close', () => {
            if (state.viewMode === '3d' && !document.querySelector('dialog[open]')) setViewMode('3d');
        }));
        document.querySelectorAll('[data-surface-for]').forEach(button => button.addEventListener('click', () => {
            const control = $(button.dataset.surfaceFor);
            control.value = button.dataset.value;
            control.dispatchEvent(new Event('change', { bubbles: true }));
        }));
        document.querySelectorAll('[data-level]').forEach(button => button.addEventListener('click', () => {
            $('terrain-level').value = button.dataset.level;
            $('terrain-level').dispatchEvent(new Event('input', { bubbles: true }));
        }));
        $('choose-folder').addEventListener('click', chooseFolder);
        $('folder-button').addEventListener('click', () => showDialog('folder-dialog'));
        $('use-fallback').addEventListener('click', enableFallback);
        $('restore-folder').addEventListener('click', reconnectFolder);
        $('folder-input').addEventListener('change', event => {
            const files = new Map(), horizonDirectories = new Set();
            for (const file of event.target.files) {
                const relative = file.webkitRelativePath || file.name;
                const parts = relative.split('/'), filename = parts.length > 1 ? parts.slice(1).join('/') : file.name;
                const directory = filename.split('/')[0];
                if (filename.includes('/') && model.asciiCaseFold(directory) === 'horizons') horizonDirectories.add(directory);
                if (!filename.includes('/') || /^horizons\/[^/]+\.png$/i.test(filename)) files.set(filename, file);
            }
            const horizonWarnings = [];
            if (horizonDirectories.size > 1) {
                horizonWarnings.push({ path: 'horizons', message: 'Conflicting horizon folders: ' + Array.from(horizonDirectories).join(' and ') + '.' });
                for (const filename of files.keys()) if (/^horizons\//i.test(filename)) files.delete(filename);
            }
            const first = event.target.files[0], name = first ? (first.webkitRelativePath || '').split('/')[0] || 'selected folder' : 'selected folder';
            if (files.size) loadFolder(files, null, name, horizonWarnings);
        });
        $('folder-dialog').addEventListener('cancel', event => { if (!state.ready) event.preventDefault(); });
        $('sidebar-toggle').addEventListener('click', () => setSidebarCollapsed(!state.sidebarCollapsed));
        document.querySelectorAll('[data-close]').forEach(button => button.addEventListener('click', () => closeDialog(button.dataset.close)));
        document.querySelectorAll('[data-tool]').forEach(button => button.addEventListener('click', () => {
            if (button.dataset.tool === 'paste') startPaste(); else updateTool(button.dataset.tool);
        }));
        $('copy-selection').addEventListener('click', () => copySelection());
        $('cut-selection').addEventListener('click', () => copySelection(true));
        $('flip-selection-horizontal').addEventListener('click', () => flipSelection('horizontal'));
        $('flip-selection-vertical').addEventListener('click', () => flipSelection('vertical'));
        const panelButtons = Array.from(document.querySelectorAll('[data-editor-panel]'));
        panelButtons.forEach(button => {
            button.addEventListener('click', () => selectPanel(button.dataset.editorPanel));
            button.addEventListener('keydown', event => {
                if (!['ArrowLeft', 'ArrowRight', 'Home', 'End'].includes(event.key)) return;
                event.preventDefault(); event.stopPropagation();
                const index = event.key === 'Home' ? 0 : event.key === 'End' ? panelButtons.length - 1
                    : (panelButtons.indexOf(button) + (event.key === 'ArrowRight' ? 1 : -1) + panelButtons.length) % panelButtons.length;
                panelButtons[index].focus(); selectPanel(panelButtons[index].dataset.editorPanel);
            });
        });
        document.querySelectorAll('[data-piece-direction]').forEach(button => button.addEventListener('click', () => setDirection(Number(button.dataset.pieceDirection))));
        document.querySelectorAll('[data-shore-direction]').forEach(button => button.addEventListener('click', () => setShoreDirection(Number(button.dataset.shoreDirection))));
        document.querySelectorAll('[data-paint-size]').forEach(button => button.addEventListener('click', () => {
            const size = Number(button.dataset.paintSize);
            if (!state.ready || !model.PAINT_BRUSH_SIZES.includes(size)) return;
            finishDrag(); state.lowerSurface = null; state.paintSize = size; updateTool('paint');
        }));
        document.querySelectorAll('[data-level-size]').forEach(button => button.addEventListener('click', () => {
            const size = Number(button.dataset.levelSize);
            if (!state.ready || !model.LEVEL_BRUSH_SIZES.includes(size)) return;
            finishDrag(); state.levelSize = size; updateTool('level');
        }));
        document.querySelectorAll('[data-raise-lower-size]').forEach(button => button.addEventListener('click', () => {
            const size = Number(button.dataset.raiseLowerSize);
            if (!state.ready || !model.RAISE_LOWER_BRUSH_SIZES.includes(size)) return;
            finishDrag(); state.raiseLowerSize = size; updateTool(state.tool === 'lower' ? 'lower' : 'raise');
        }));
        document.querySelectorAll('[data-pine-size]').forEach(button => button.addEventListener('click', () => {
            const size = Number(button.dataset.pineSize);
            if (!state.ready || !state.selected?.pineCount || !model.PINE_BRUSH_SIZES.includes(size)) return;
            finishDrag(); state.pineSize = size; updateTool('place'); renderSelection();
        }));
        document.querySelectorAll('[data-lower-surface]').forEach(button => button.addEventListener('click', () => {
            if (!state.ready) return;
            finishDrag(); state.lowerSurface = Number(button.dataset.lowerSurface); updateTool('paint');
        }));
        $('terrain-level').addEventListener('input', () => { $('level-output').textContent = $('terrain-level').value + ' / 4'; syncVisualControls(); });
        $('terrain-surface').addEventListener('change', () => {
            finishDrag(); state.lowerSurface = null;
            if (!['water-corner', 'level'].includes(state.tool)) updateTool('paint');
            else syncVisualControls();
        });
        $('shore-surface').addEventListener('change', () => { finishDrag(); syncVisualControls(); scheduleDraw(); });
        $('road-surface').addEventListener('change', () => { renderPalette(); updateTool('place'); });
        $('piece-group').addEventListener('change', () => { state.group = Number($('piece-group').value); renderPalette(); updateTool('place'); });
        $('undo').addEventListener('click', () => historyEdit());
        $('redo').addEventListener('click', () => historyEdit(true));
        $('new-track').addEventListener('click', () => { if (canDiscard()) { showDialog('new-dialog'); $('new-name').select(); } });
        $('new-form').addEventListener('submit', event => { event.preventDefault(); try { const doc = new model.Document(Number($('new-width').value), Number($('new-height').value)); setDocument(doc, $('new-name').value.trim() || 'Untitled'); closeDialog('new-dialog'); message('New track ready.'); } catch (error) { message(error.message, true); } });
        $('load-track').addEventListener('click', () => $('track-file-input').click());
        $('track-file-input').addEventListener('change', event => { loadTrack(event.target.files[0]); event.target.value = ''; });
        $('save-track').addEventListener('click', openSave); $('save-form').addEventListener('submit', saveTrack);
        $('track-horizon').addEventListener('change', () => {
            finishDrag();
            const selected = $('track-horizon').selectedOptions[0], filename = selected?.dataset.customHorizon;
            try {
                if (filename) state.doc.setCustomHorizon(filename); else state.doc.setHorizon(Number(selected.value));
                refreshDocument(); message('Horizon set to ' + (state.doc.customHorizon ? state.doc.customHorizon.replace(/\.png$/i, '') : model.HORIZONS[state.doc.horizon]) + '.');
            } catch (error) { renderHorizonChoices(); message(error.message, true); }
        });
        $('notes-button').addEventListener('click', () => { $('track-notes').value = state.doc.notes; updateNotesCount(); showDialog('notes-dialog'); });
        $('track-notes').addEventListener('input', updateNotesCount);
        $('notes-form').addEventListener('submit', event => { event.preventDefault(); try { state.doc.setNotes($('track-notes').value); refreshDocument(); closeDialog('notes-dialog'); message('Updated track notes.'); } catch (error) { $('notes-error').textContent = error.message; } });
        $('check-track').addEventListener('click', checkTrack);
        $('fit-map').addEventListener('click', fitMap);
        $('zoom-in').addEventListener('click', () => zoom(1.25)); $('zoom-out').addEventListener('click', () => zoom(.8));
        $('show-grid').addEventListener('change', scheduleDraw); $('show-heights').addEventListener('change', scheduleDraw);
        canvas.addEventListener('contextmenu', event => event.preventDefault());
        canvas.addEventListener('wheel', event => { event.preventDefault(); const p = pointAt(event); zoom(Math.exp(-event.deltaY * .0015), p.px, p.py); }, { passive: false });
        canvas.addEventListener('pointerdown', event => {
            if (!state.ready || state.loading || state.drag || state.navigatorDrag || event.button < 0 || event.button > 2) return;
            event.preventDefault(); canvas.focus({ preventScroll: true });
            const p = pointAt(event), panning = event.button !== 0 || state.space || state.tool === 'pan';
            const selecting = !panning && state.tool === 'select', pasting = !panning && state.tool === 'paste';
            if (selecting && (p.x < 0 || p.y < 0 || p.x >= state.doc.width || p.y >= state.doc.height)) return;
            state.drag = { id: event.pointerId, buttonMask: [1, 4, 2][event.button], panning, selecting, pasting, anchor: p, previousSelection: state.selection,
                x: event.clientX, y: event.clientY, visited: new Set(), adjustedCorners: new Set(), editing: !panning && !selecting && !pasting, tool: state.tool };
            canvas.setPointerCapture(event.pointerId);
            updateCanvasCursor();
            if (selecting) updateAreaSelection(p);
            else if (pasting) pasteAt(p);
            else if (!panning) { state.doc.beginTransaction(state.drag.tool === 'place' ? 'Place track pieces' : 'Edit ' + state.drag.tool); applyAt(p, state.drag.tool); }
            hoverAt(p);
        });
        canvas.addEventListener('pointermove', event => {
            const drag = state.drag;
            if (drag && drag.id !== event.pointerId) return;
            if (drag && drag.id === event.pointerId) {
                // A second mouse button changes `buttons` without another pointerdown.
                // Commit the preceding stroke, then latch into right-button panning.
                if ((event.buttons & 2) && drag.buttonMask !== 2) {
                    if (drag.editing) { state.doc.endTransaction(); drag.editing = false; refreshDocument(); }
                    if (drag.selecting) { state.selection = drag.previousSelection; drag.selecting = false; updateClipboardControls(); }
                    drag.panning = true; drag.buttonMask = 2;
                    drag.x = event.clientX; drag.y = event.clientY;
                    updateCanvasCursor();
                }
                if (!(event.buttons & drag.buttonMask)) { finishDrag(); hoverAt(pointAt(event)); return; }
                if (drag.panning) { view.x += event.clientX - drag.x; view.y += event.clientY - drag.y; }
                else if (drag.selecting) updateAreaSelection(pointAt(event));
                else if (!drag.pasting) applyAt(pointAt(event), drag.tool);
                drag.x = event.clientX; drag.y = event.clientY;
            }
            hoverAt(pointAt(event));
        });
        canvas.addEventListener('pointerup', event => {
            if (state.drag?.id !== event.pointerId) return;
            if (state.drag.selecting) updateAreaSelection(pointAt(event));
            finishDrag();
        });
        canvas.addEventListener('pointercancel', event => { if (state.drag?.id === event.pointerId) finishDrag(true); });
        canvas.addEventListener('lostpointercapture', event => { if (state.drag?.id === event.pointerId) finishDrag(); });
        canvas.addEventListener('pointerleave', () => { if (!state.drag) { state.hover = null; scheduleDraw(); } });
        minimap.addEventListener('pointerdown', event => {
            if (!state.ready || state.loading || state.drag || state.navigatorDrag || event.button !== 0) return;
            event.preventDefault();
            state.navigatorDrag = { id: event.pointerId };
            state.hover = null;
            minimap.setPointerCapture(event.pointerId);
            minimap.style.cursor = 'grabbing'; updateCanvasCursor();
            panFromNavigator(event);
        });
        minimap.addEventListener('contextmenu', event => event.preventDefault());
        minimap.addEventListener('pointermove', event => {
            if (state.navigatorDrag?.id !== event.pointerId) return;
            if (!(event.buttons & 1)) { finishNavigatorDrag(); return; }
            panFromNavigator(event);
        });
        for (const name of ['pointerup', 'pointercancel', 'lostpointercapture']) {
            minimap.addEventListener(name, event => { if (state.navigatorDrag?.id === event.pointerId) finishNavigatorDrag(); });
        }
        document.addEventListener('keydown', event => {
            if (!state.ready || state.loading || editableTarget(event.target) || document.querySelector('dialog[open]')) return;
            if (event.target.closest('button') && (event.key === 'Enter' || event.code === 'Space')) return;
            const ctrl = event.ctrlKey || event.metaKey, key = event.key.toLowerCase();
            if (ctrl && key === 's') { event.preventDefault(); finishDrag(); openSave(); }
            else if (ctrl && key === 'o') { event.preventDefault(); $('track-file-input').click(); }
            else if (ctrl && (key === 'z' || key === 'y')) { event.preventDefault(); historyEdit(key === 'y' || event.shiftKey); }
            else if (!ctrl && !event.altKey && key === 'c') { event.preventDefault(); checkTrack(); }
            else if (state.viewMode === '3d') return;
            else if (ctrl && (key === 'c' || key === 'x') && state.selection?.objects.length) { event.preventDefault(); copySelection(key === 'x'); }
            else if (ctrl && key === 'v' && state.clipboard?.objects.length) { event.preventDefault(); startPaste(); }
            else if (ctrl || event.altKey) return;
            else if (event.code === 'Space') { event.preventDefault(); state.space = true; updateCanvasCursor(); }
            else if (key === 'e' || key === 'q') { event.preventDefault(); rotate(key === 'e' ? 1 : -1); }
            else if (key === 'b') updateTool('place'); else if (key === 'r') updateTool('erase'); else if (key === 'h') updateTool('pan'); else if (key === 's') updateTool('select');
            else if (/^F([1-9]|10)$/.test(event.key)) {
                const group = Number(event.key.slice(1));
                if (model.groups.some(g => g.id === group) && group !== 2 && group !== 3) { event.preventDefault(); state.group = group; $('piece-group').value = group; renderPalette(); updateTool('place'); }
            } else if (key === '+' || key === '=') { event.preventDefault(); zoom(1.25); } else if (key === '-') { event.preventDefault(); zoom(.8); }
            else if (event.key.startsWith('Arrow')) {
                event.preventDefault();
                state.cursor.x = Math.max(0, Math.min(state.doc.width - 1, state.cursor.x + (event.key === 'ArrowRight' ? 1 : event.key === 'ArrowLeft' ? -1 : 0)));
                state.cursor.y = Math.max(0, Math.min(state.doc.height - 1, state.cursor.y + (event.key === 'ArrowDown' ? 1 : event.key === 'ArrowUp' ? -1 : 0)));
                const size = baseTile * view.zoom, x = view.x + state.cursor.x * size, y = view.y + state.cursor.y * size;
                if (x < 0 || x + size > view.width) view.x = view.width / 2 - (state.cursor.x + .5) * size;
                if (y < 0 || y + size > view.height) view.y = view.height / 2 - (state.cursor.y + .5) * size;
                hoverAt({ ...state.cursor, cornerX: state.cursor.x, cornerY: state.cursor.y });
            } else if (key === 'enter' || key === 'delete' || key === 'backspace') {
                event.preventDefault();
                const point = { ...state.cursor, cornerX: state.cursor.x, cornerY: state.cursor.y };
                if (key === 'enter' && state.tool === 'paste') pasteAt(point);
                else if (key === 'enter' && state.tool === 'select') { state.selection = state.doc.selection({ x: point.x, y: point.y, width: 1, height: 1 }); updateClipboardControls(); describeSelection(); scheduleDraw(); }
                else { state.doc.transaction('Edit tile', () => applyAt(point, key === 'enter' ? state.tool : 'erase')); refreshDocument(); }
            } else if (key === 'escape') {
                const wasSelecting = state.drag?.selecting;
                finishDrag(true); finishNavigatorDrag();
                if (state.tool === 'paste') updateTool('select');
                else if (state.tool === 'select' && !wasSelecting) state.selection = null;
                state.hover = null; updateClipboardControls(); scheduleDraw();
            }
        });
        document.addEventListener('keyup', event => { if (event.code === 'Space') { state.space = false; updateCanvasCursor(); } });
        window.addEventListener('blur', () => { state.space = false; finishDrag(); finishNavigatorDrag(); updateCanvasCursor(); });
        window.addEventListener('beforeunload', event => { if (state.dirty) { event.preventDefault(); event.returnValue = ''; } });
        const container = $('canvas-container');
        container.addEventListener('dragover', event => { if (state.ready) { event.preventDefault(); event.dataTransfer.dropEffect = 'copy'; } });
        container.addEventListener('drop', event => { event.preventDefault(); if (state.ready) loadTrack(event.dataTransfer.files[0]); });
        if (window.ResizeObserver) new ResizeObserver(resizeCanvas).observe(container); else window.addEventListener('resize', resizeCanvas);
    }
    function start() {
        installEvents(); resizeCanvas(); showDialog('folder-dialog');
        model = window.TrackEditorModel;
        if (!model || !window.TrackEditorResources) {
            folderMessage('Editor could not be loaded. Reopen or re-download the track editor.');
            $('choose-folder').disabled = true; $('folder-input').disabled = true;
            return;
        }
        $('editor-version').textContent = 'v' + model.VERSION;
        renderHorizonChoices();
        buildGroups(); syncVisualControls(); showPanel(state.panel);
        if (!window.showDirectoryPicker) enableFallback();
        if (window.showDirectoryPicker) rememberFolder().then(folder => {
            if (!folder || !folder.requestPermission) return;
            state.remembered = folder; $('restore-folder').hidden = false; $('restore-folder-label').textContent = 'Reconnect ' + folder.name;
        }).catch(() => {});
    }
    start();
}());
