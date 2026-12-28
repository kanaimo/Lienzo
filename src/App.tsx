/**
 * @license
 * SPDX-License-Identifier: Apache-2.0
 */

import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import {
  ChevronDown,
  ChevronRight,
  Columns2,
  Copy,
  Download,
  Eraser,
  Eye,
  EyeOff,
  Film,
  FlipHorizontal2,
  FolderOpen,
  Layers,
  Lock,
  Maximize2,
  Minimize2,
  Palette,
  PanelLeftClose,
  PanelLeftOpen,
  Pause,
  Pin,
  PinOff,
  Pipette,
  Play,
  Plus,
  RotateCcw,
  Ruler,
  Search,
  SlidersHorizontal,
  Trash2,
  Unlock,
  X,
} from 'lucide-react';

type ThemeId = 'obsidian' | 'slate' | 'paper';
type RulerId = 'none' | 'linear' | 'parallel' | 'ellipse' | 'symmetry';
type BlendMode = 'Normal' | 'Multiply' | 'Add';
type BrushId = 'gpen' | 'pencil' | 'airbrush' | 'mixer';
type VirtualCategory = 'Personajes' | 'Estudios' | 'Pruebas';

interface MockLayer {
  id: string;
  name: string;
  kind: 'raster' | 'group';
  parentId: string | null;
  visible: boolean;
  locked: boolean;
  clipping: boolean;
  opacity: number;
  blendMode: BlendMode;
  hold: number; // Duración como hoja de bloc / frame de animación
  expanded: boolean;
  thumbTint: string;
  previewKind: 'ink' | 'wash' | 'accent' | 'group' | 'blank';
}

interface MockProject {
  id: string;
  name: string;
  category: VirtualCategory;
  pinned: boolean;
  modified: string;
  sizeKB: number;
  paperColor: string;
  showPaper: boolean;
  dirty: boolean;
  activeLayerId: string;
  activeGroupId: string | null;
  layers: MockLayer[];
}

interface StudioTheme {
  id: ThemeId;
  name: string;
  bg: string;
  tabStripBg: string;
  panel: string;
  surface: string;
  surfaceHover: string;
  border: string;
  text: string;
  muted: string;
  accent: string;
  accentSoft: string;
}

const THEMES: Record<ThemeId, StudioTheme> = {
  obsidian: {
    id: 'obsidian',
    name: 'Grafito Obsidian',
    bg: '#16181F',
    tabStripBg: '#0E1015',
    panel: '#14161D',
    surface: '#1E212B',
    surfaceHover: '#282C38',
    border: '#2B303E',
    text: '#F1F5F9',
    muted: '#94A3B8',
    accent: '#7C3AED',
    accentSoft: '#2E2249',
  },
  slate: {
    id: 'slate',
    name: 'Noche Pizarra',
    bg: '#0E1118',
    tabStripBg: '#080A0F',
    panel: '#0C0F16',
    surface: '#161A26',
    surfaceHover: '#202638',
    border: '#242A3B',
    text: '#F8FAFC',
    muted: '#9CA3AF',
    accent: '#0284C7',
    accentSoft: '#152F47',
  },
  paper: {
    id: 'paper',
    name: 'Papel Cálido',
    bg: '#E6E0D4',
    tabStripBg: '#CEC7B8',
    panel: '#DDD6C8',
    surface: '#D2CABE',
    surfaceHover: '#C6BEB0',
    border: '#B8AF9F',
    text: '#1E293B',
    muted: '#57534E',
    accent: '#B45309',
    accentSoft: '#E5D3BA',
  },
};

const INITIAL_PROJECTS: MockProject[] = [
  {
    id: 'proj-botanical',
    name: 'Estudio Botánico.canvas',
    category: 'Estudios',
    pinned: true,
    modified: 'Hoy 08:30',
    sizeKB: 420,
    paperColor: '#F7F5EF',
    showPaper: true,
    dirty: false,
    activeLayerId: 'l-ink',
    activeGroupId: null,
    layers: [
      {
        id: 'l-group-flores',
        name: 'Composición Floral',
        kind: 'group',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#64748B',
        previewKind: 'group',
      },
      {
        id: 'l-ink',
        name: 'Tinta principal',
        kind: 'raster',
        parentId: 'l-group-flores',
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 2,
        expanded: true,
        thumbTint: '#18181B',
        previewKind: 'ink',
      },
      {
        id: 'l-shadow',
        name: 'Sombras Multiply',
        kind: 'raster',
        parentId: 'l-group-flores',
        visible: true,
        locked: false,
        clipping: true,
        opacity: 0.65,
        blendMode: 'Multiply',
        hold: 1,
        expanded: true,
        thumbTint: '#4F46E5',
        previewKind: 'wash',
      },
      {
        id: 'l-glow',
        name: 'Luces cálidas',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 0.85,
        blendMode: 'Add',
        hold: 1,
        expanded: true,
        thumbTint: '#F59E0B',
        previewKind: 'accent',
      },
      {
        id: 'l-sketch',
        name: 'Boceto grafito',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 0.45,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#0EA5E9',
        previewKind: 'wash',
      },
    ],
  },
  {
    id: 'proj-character',
    name: 'Flipbook_Salto.canvas',
    category: 'Personajes',
    pinned: true,
    modified: 'Hoy 08:10',
    sizeKB: 890,
    paperColor: '#F4F1EA',
    showPaper: true,
    dirty: true,
    activeLayerId: 'c-f1',
    activeGroupId: null,
    layers: [
      {
        id: 'c-f1',
        name: 'Hoja 1 · Impulso',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 2,
        expanded: true,
        thumbTint: '#0F172A',
        previewKind: 'ink',
      },
      {
        id: 'c-f2',
        name: 'Hoja 2 · Aire',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#E11D48',
        previewKind: 'wash',
      },
      {
        id: 'c-f3',
        name: 'Hoja 3 · Caída',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 2,
        expanded: true,
        thumbTint: '#0284C7',
        previewKind: 'accent',
      },
    ],
  },
  {
    id: 'proj-ink',
    name: 'Pruebas_Simetria.canvas',
    category: 'Pruebas',
    pinned: false,
    modified: 'Ayer 18:02',
    sizeKB: 215,
    paperColor: '#FAF9F5',
    showPaper: true,
    dirty: false,
    activeLayerId: 's-mandala',
    activeGroupId: null,
    layers: [
      {
        id: 's-mandala',
        name: 'Trazo simétrico',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#111827',
        previewKind: 'ink',
      },
      {
        id: 's-guides',
        name: 'Guía radial',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: true,
        clipping: false,
        opacity: 0.4,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#0284C7',
        previewKind: 'accent',
      },
    ],
  },
  {
    id: 'proj-sheet',
    name: 'Referencia_Paleta.canvas',
    category: 'Estudios',
    pinned: false,
    modified: 'Hace 2 días',
    sizeKB: 310,
    paperColor: '#EFECE3',
    showPaper: true,
    dirty: false,
    activeLayerId: 'r-pal',
    activeGroupId: null,
    layers: [
      {
        id: 'r-pal',
        name: 'Estudio de color',
        kind: 'raster',
        parentId: null,
        visible: true,
        locked: false,
        clipping: false,
        opacity: 1,
        blendMode: 'Normal',
        hold: 1,
        expanded: true,
        thumbTint: '#D97706',
        previewKind: 'wash',
      },
    ],
  },
];

const CATEGORIES: VirtualCategory[] = ['Personajes', 'Estudios', 'Pruebas'];

const BRUSHES: { id: BrushId; label: string; size: number; hardness: number }[] = [
  { id: 'gpen', label: 'Entintado G-Pen', size: 10, hardness: 94 },
  { id: 'pencil', label: 'Lápiz Grafito 2B', size: 7, hardness: 68 },
  { id: 'airbrush', label: 'Aerógrafo Suave', size: 38, hardness: 22 },
  { id: 'mixer', label: 'Pincel de Mezcla', size: 22, hardness: 55 },
];

const RULERS: { id: RulerId; label: string }[] = [
  { id: 'none', label: 'Sin regla' },
  { id: 'linear', label: 'Lineal' },
  { id: 'parallel', label: 'Paralelas' },
  { id: 'ellipse', label: 'Elipse' },
  { id: 'symmetry', label: 'Simetría' },
];

function hsvToHex(hDeg: number, s: number, v: number): string {
  const c = v * s;
  const x = c * (1 - Math.abs(((hDeg / 60) % 2) - 1));
  const m = v - c;
  let r = 0;
  let g = 0;
  let b = 0;
  if (hDeg < 60) [r, g, b] = [c, x, 0];
  else if (hDeg < 120) [r, g, b] = [x, c, 0];
  else if (hDeg < 180) [r, g, b] = [0, c, x];
  else if (hDeg < 240) [r, g, b] = [0, x, c];
  else if (hDeg < 300) [r, g, b] = [x, 0, c];
  else [r, g, b] = [c, 0, x];
  const toHex = (n: number) =>
    Math.round((n + m) * 255)
      .toString(16)
      .padStart(2, '0')
      .toUpperCase();
  return `#${toHex(r)}${toHex(g)}${toHex(b)}`;
}

function drawInitialLayerArtwork(cvs: HTMLCanvasElement, layerId: string) {
  const ctx = cvs.getContext('2d');
  if (!ctx) return;
  ctx.clearRect(0, 0, cvs.width, cvs.height);

  if (layerId === 'l-ink') {
    ctx.save();
    ctx.strokeStyle = '#18181B';
    ctx.lineWidth = 3.2;
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';

    const drawFlower = (cx: number, cy: number, r: number, petals: number) => {
      for (let i = 0; i < petals; i++) {
        const a = (i / petals) * Math.PI * 2;
        ctx.save();
        ctx.translate(cx, cy);
        ctx.rotate(a);
        ctx.beginPath();
        ctx.ellipse(r * 0.72, 0, r * 0.52, r * 0.16, 0, 0, Math.PI * 2);
        ctx.fillStyle = '#FFFFFF';
        ctx.fill();
        ctx.stroke();
        ctx.restore();
      }
      ctx.beginPath();
      ctx.arc(cx, cy, r * 0.28, 0, Math.PI * 2);
      ctx.fillStyle = '#18181B';
      ctx.fill();
    };

    ctx.beginPath();
    ctx.moveTo(310, 480);
    ctx.quadraticCurveTo(300, 340, 270, 220);
    ctx.moveTo(490, 480);
    ctx.quadraticCurveTo(475, 360, 445, 290);
    ctx.moveTo(190, 480);
    ctx.quadraticCurveTo(185, 380, 175, 325);
    ctx.stroke();

    drawFlower(270, 210, 74, 14);
    drawFlower(445, 285, 58, 12);
    drawFlower(175, 320, 44, 10);

    const drawButterfly = (bx: number, by: number, scale: number, rot: number) => {
      ctx.save();
      ctx.translate(bx, by);
      ctx.rotate(rot);
      ctx.scale(scale, scale);
      ctx.fillStyle = '#18181B';
      ctx.beginPath();
      ctx.ellipse(-9, -6, 10, 7, -0.4, 0, Math.PI * 2);
      ctx.ellipse(9, -6, 10, 7, 0.4, 0, Math.PI * 2);
      ctx.ellipse(-6, 6, 7, 5, 0.4, 0, Math.PI * 2);
      ctx.ellipse(6, 6, 7, 5, -0.4, 0, Math.PI * 2);
      ctx.fill();
      ctx.restore();
    };
    drawButterfly(165, 140, 1.0, -0.35);
    drawButterfly(450, 165, 1.15, 0.35);
    drawButterfly(565, 275, 0.85, -0.2);
    ctx.restore();
  } else if (layerId === 'l-shadow') {
    ctx.fillStyle = 'rgba(79, 70, 229, 0.25)';
    ctx.beginPath();
    ctx.arc(285, 225, 58, 0, Math.PI * 2);
    ctx.arc(455, 295, 42, 0, Math.PI * 2);
    ctx.fill();
  } else if (layerId === 'l-glow') {
    ctx.fillStyle = 'rgba(245, 158, 11, 0.28)';
    ctx.beginPath();
    ctx.arc(260, 195, 34, 0, Math.PI * 2);
    ctx.fill();
  } else if (layerId === 'l-sketch') {
    ctx.strokeStyle = 'rgba(14, 165, 233, 0.45)';
    ctx.lineWidth = 2;
    ctx.setLineDash([6, 4]);
    ctx.beginPath();
    ctx.arc(270, 210, 110, 0, Math.PI * 2);
    ctx.stroke();
  } else if (layerId === 'c-f1' || layerId === 'c-f2' || layerId === 'c-f3') {
    const yOff = layerId === 'c-f1' ? 315 : layerId === 'c-f2' ? 165 : 275;
    const xOff = layerId === 'c-f1' ? 230 : layerId === 'c-f2' ? 360 : 490;
    const ry = layerId === 'c-f1' ? 34 : layerId === 'c-f2' ? 48 : 38;
    ctx.strokeStyle = '#0F172A';
    ctx.lineWidth = 3.5;
    ctx.fillStyle = layerId === 'c-f2' ? 'rgba(225, 29, 72, 0.22)' : 'rgba(2, 132, 199, 0.16)';
    ctx.beginPath();
    ctx.ellipse(xOff, yOff, 42, ry, 0, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    ctx.beginPath();
    ctx.moveTo(120, 360);
    ctx.lineTo(600, 360);
    ctx.strokeStyle = '#64748B';
    ctx.lineWidth = 2;
    ctx.stroke();
  } else if (layerId === 's-mandala') {
    ctx.strokeStyle = '#111827';
    ctx.lineWidth = 2.4;
    for (let i = 0; i < 8; i++) {
      const a = (i / 8) * Math.PI * 2;
      ctx.beginPath();
      ctx.ellipse(
        360 + Math.cos(a) * 65,
        245 + Math.sin(a) * 65,
        44,
        18,
        a,
        0,
        Math.PI * 2
      );
      ctx.stroke();
    }
  } else if (layerId === 'r-pal') {
    const swatches = ['#D94436', '#EBB93A', '#2563EB', '#229A6C', '#1F2937'];
    swatches.forEach((col, i) => {
      ctx.fillStyle = col;
      ctx.beginPath();
      ctx.arc(140 + i * 110, 190, 36, 0, Math.PI * 2);
      ctx.fill();
    });
  }
}

function LayerThumbPreview({
  layer,
  paperColor,
}: {
  layer: MockLayer;
  paperColor: string;
}) {
  return (
    <div
      className="relative w-5 h-4 rounded-[3px] overflow-hidden shrink-0 border border-black/25"
      style={{ backgroundColor: layer.kind === 'group' ? 'transparent' : paperColor }}
    >
      {layer.kind === 'group' ? (
        <div className="w-full h-full flex items-center justify-center">
          <FolderOpen className="w-3 h-3 opacity-80" />
        </div>
      ) : (
        <svg viewBox="0 0 40 28" className="w-full h-full">
          {layer.previewKind === 'ink' && (
            <path
              d="M6 21 C12 8, 22 6, 33 17 M14 23 C18 14, 24 11, 29 7"
              fill="none"
              stroke={layer.thumbTint}
              strokeWidth="2.6"
              strokeLinecap="round"
            />
          )}
          {layer.previewKind === 'wash' && (
            <ellipse cx="20" cy="14" rx="12" ry="8" fill={layer.thumbTint} fillOpacity="0.45" />
          )}
          {layer.previewKind === 'accent' && (
            <circle cx="22" cy="13" r="6" fill={layer.thumbTint} fillOpacity="0.7" />
          )}
        </svg>
      )}
    </div>
  );
}

// Cabecera colapsable estilo Blender (N-Panel / Properties)
function BlenderSection({
  title,
  open,
  onToggle,
  theme,
  rightSlot,
  children,
}: {
  title: string;
  open: boolean;
  onToggle: () => void;
  theme: StudioTheme;
  rightSlot?: React.ReactNode;
  children: React.ReactNode;
}) {
  return (
    <div
      className="rounded-md border overflow-hidden"
      style={{ borderColor: theme.border, backgroundColor: theme.surface }}
    >
      <div
        onClick={onToggle}
        className="px-2.5 py-1.5 flex items-center justify-between cursor-pointer select-none transition-colors"
        style={{ backgroundColor: theme.panel }}
      >
        <div className="flex items-center gap-1.5 text-[11px] font-semibold">
          {open ? (
            <ChevronDown className="w-3.5 h-3.5 opacity-75" />
          ) : (
            <ChevronRight className="w-3.5 h-3.5 opacity-75" />
          )}
          <span>{title}</span>
        </div>
        {rightSlot && (
          <div onClick={(e) => e.stopPropagation()}>{rightSlot}</div>
        )}
      </div>
      {open && <div className="p-2.5 space-y-2.5">{children}</div>}
    </div>
  );
}

export default function App() {
  const [themeId, setThemeId] = useState<ThemeId>('obsidian');
  const theme = THEMES[themeId];

  const [projects, setProjects] = useState<MockProject[]>(INITIAL_PROJECTS);
  const [activeProjectId, setActiveProjectId] = useState<string>('proj-botanical');
  const [splitProjectId, setSplitProjectId] = useState<string | null>(null);

  // Paneles principales colapsables estilo Blender
  const [showArcSidebar, setShowArcSidebar] = useState(true);
  const [showArtistDock, setShowArtistDock] = useState(true);
  const [secColorOpen, setSecColorOpen] = useState(true);
  const [secGodetOpen, setSecGodetOpen] = useState(true);
  const [secBrushOpen, setSecBrushOpen] = useState(true);
  const [rulerDockerOpen, setRulerDockerOpen] = useState(false);
  const [showLayerTreeDrawer, setShowLayerTreeDrawer] = useState(false);

  // Dinámica unificada de Animación sobre las mismas Capas ("hojas de un bloc")
  const [flipbookMode, setFlipbookMode] = useState(false);
  const [onionSkin, setOnionSkin] = useState(true);
  const [isPlayingFlipbook, setIsPlayingFlipbook] = useState(false);
  const [fps, setFps] = useState(6);

  const [zenMode, setZenMode] = useState(false);
  const [showNotesModal, setShowNotesModal] = useState(false);

  // Popover contextual debajo de la pestaña activa
  const [layerPopoverId, setLayerPopoverId] = useState<string | null>(null);
  const [renamingLayerId, setRenamingLayerId] = useState<string | null>(null);

  // Búsqueda
  const [vaultSearch, setVaultSearch] = useState('');
  const [layerSearch, setLayerSearch] = useState('');
  const [layerFilter, setLayerFilter] = useState<'all' | 'visible' | 'locked'>('all');

  // Pintura vs Pincel
  const [hue, setHue] = useState(220);
  const [sat, setSat] = useState(0.75);
  const [val, setVal] = useState(0.18);
  const activeHex = useMemo(() => hsvToHex(hue, sat, val), [hue, sat, val]);
  const [colorOpacity, setColorOpacity] = useState(100);
  const [colorFlow, setColorFlow] = useState(100);
  const [colorHistory, setColorHistory] = useState<string[]>([
    '#141820',
    '#D94436',
    '#2563EB',
    '#10B981',
    '#F59E0B',
    '#F6F4EE',
  ]);

  const [brushId, setBrushId] = useState<BrushId>('gpen');
  const [brushSize, setBrushSize] = useState(10);
  const [brushHardness, setBrushHardness] = useState(94);
  const [eraserMode, setEraserMode] = useState(false);
  const [eyedropperMode, setEyedropperMode] = useState(false);

  // Cámara independiente por vista
  const [ruler, setRuler] = useState<RulerId>('none');
  const [mirrorPrimary, setMirrorPrimary] = useState(false);
  const [mirrorSplit, setMirrorSplit] = useState(false);
  const [zoomPrimary, setZoomPrimary] = useState(100);
  const [zoomSplit, setZoomSplit] = useState(75);

  // Buffers reales POR CAPA (para visibilidad, opacidad, Flipbook hoja por hoja y Onion Skin reales)
  const layerBuffersRef = useRef<Record<string, HTMLCanvasElement>>({});
  const primaryCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const splitCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const mixCanvasRef = useRef<HTMLCanvasElement | null>(null);
  const drawingPaneRef = useRef<'primary' | 'split' | null>(null);
  const lastPtRef = useRef<{ x: number; y: number } | null>(null);
  const isMixingRef = useRef(false);

  const activeProject =
    projects.find((p) => p.id === activeProjectId) ?? projects[0];
  const splitProject = splitProjectId
    ? projects.find((p) => p.id === splitProjectId) ?? null
    : null;

  const activeLayer =
    activeProject.layers.find((l) => l.id === activeProject.activeLayerId) ??
    activeProject.layers[0];

  const getOrCreateLayerBuffer = useCallback((layerId: string) => {
    if (!layerBuffersRef.current[layerId]) {
      const off = document.createElement('canvas');
      off.width = 720;
      off.height = 480;
      drawInitialLayerArtwork(off, layerId);
      layerBuffersRef.current[layerId] = off;
    }
    return layerBuffersRef.current[layerId];
  }, []);

  const compositeProjectToCanvas = useCallback(
    (proj: MockProject, target: HTMLCanvasElement | null) => {
      if (!target) return;
      const ctx = target.getContext('2d');
      if (!ctx) return;
      ctx.clearRect(0, 0, target.width, target.height);

      const rasterLayers = proj.layers.filter((l) => l.kind === 'raster');
      if (flipbookMode && proj.id === activeProject.id) {
        // Modo Flipbook / Hojas de bloc: muestra la hoja activa (y opcionalmente Onion Skin de la anterior/siguiente)
        const activeIdx = rasterLayers.findIndex((l) => l.id === proj.activeLayerId);
        const curIdx = activeIdx >= 0 ? activeIdx : 0;

        if (onionSkin && curIdx > 0) {
          const prevLayer = rasterLayers[curIdx - 1];
          const prevBuf = getOrCreateLayerBuffer(prevLayer.id);
          ctx.save();
          ctx.globalAlpha = 0.22;
          ctx.drawImage(prevBuf, 0, 0);
          ctx.restore();
        }
        if (onionSkin && curIdx + 1 < rasterLayers.length) {
          const nextLayer = rasterLayers[curIdx + 1];
          const nextBuf = getOrCreateLayerBuffer(nextLayer.id);
          ctx.save();
          ctx.globalAlpha = 0.14;
          ctx.drawImage(nextBuf, 0, 0);
          ctx.restore();
        }
        const curLayer = rasterLayers[curIdx];
        if (curLayer && curLayer.visible) {
          const curBuf = getOrCreateLayerBuffer(curLayer.id);
          ctx.save();
          ctx.globalAlpha = curLayer.opacity;
          ctx.drawImage(curBuf, 0, 0);
          ctx.restore();
        }
        return;
      }

      // Modo Ilustración normal: compone todas las capas visibles de abajo hacia arriba
      for (let i = rasterLayers.length - 1; i >= 0; i--) {
        const l = rasterLayers[i];
        if (!l.visible) continue;
        if (l.parentId) {
          const grp = proj.layers.find((g) => g.id === l.parentId);
          if (grp && !grp.visible) continue;
        }
        const buf = getOrCreateLayerBuffer(l.id);
        ctx.save();
        ctx.globalAlpha = l.opacity;
        ctx.globalCompositeOperation =
          l.blendMode === 'Multiply'
            ? 'multiply'
            : l.blendMode === 'Add'
            ? 'lighter'
            : 'source-over';
        ctx.drawImage(buf, 0, 0);
        ctx.restore();
      }
    },
    [flipbookMode, onionSkin, activeProject.id, getOrCreateLayerBuffer]
  );

  const syncVisibleCanvases = useCallback(() => {
    compositeProjectToCanvas(activeProject, primaryCanvasRef.current);
    if (splitProject) {
      compositeProjectToCanvas(splitProject, splitCanvasRef.current);
    }
  }, [activeProject, splitProject, compositeProjectToCanvas]);

  useEffect(() => {
    syncVisibleCanvases();
  }, [syncVisibleCanvases]);

  // Reproducción tipo Flipbook pasando las capas como hojas de bloc (respetando hold de cada capa)
  useEffect(() => {
    if (!isPlayingFlipbook || !flipbookMode) return;
    const rasterLayers = activeProject.layers.filter((l) => l.kind === 'raster');
    if (rasterLayers.length <= 1) return;

    const currentLayer =
      rasterLayers.find((l) => l.id === activeProject.activeLayerId) ??
      rasterLayers[0];
    const delayMs = Math.round((1000 / Math.max(1, fps)) * Math.max(1, currentLayer.hold));

    const timer = window.setTimeout(() => {
      const idx = rasterLayers.findIndex((l) => l.id === currentLayer.id);
      const next = rasterLayers[(idx + 1) % rasterLayers.length];
      setProjects((prev) =>
        prev.map((p) =>
          p.id === activeProject.id ? { ...p, activeLayerId: next.id } : p
        )
      );
    }, delayMs);

    return () => window.clearTimeout(timer);
  }, [
    isPlayingFlipbook,
    flipbookMode,
    fps,
    activeProject.id,
    activeProject.layers,
    activeProject.activeLayerId,
  ]);

  // Godet inicial
  useEffect(() => {
    if (!secGodetOpen) return;
    const pad = mixCanvasRef.current;
    if (!pad) return;
    const ctx = pad.getContext('2d');
    if (!ctx) return;
    ctx.fillStyle = '#2A2C34';
    ctx.fillRect(0, 0, pad.width, pad.height);
    const wells = ['#F6F4EE', '#EBB93A', '#D64436', '#2563EB', '#229A6C', '#1C1E26'];
    wells.forEach((c, idx) => {
      ctx.beginPath();
      ctx.arc(20 + idx * 36, 22, 12, 0, Math.PI * 2);
      ctx.fillStyle = c;
      ctx.fill();
    });
  }, [secGodetOpen]);

  const filteredProjects = useMemo(() => {
    const q = vaultSearch.trim().toLowerCase();
    return projects.filter((p) => p.name.toLowerCase().includes(q));
  }, [projects, vaultSearch]);

  const pinnedProjects = useMemo(
    () => filteredProjects.filter((p) => p.pinned),
    [filteredProjects]
  );

  const visibleTopLayerTabs = useMemo(() => {
    if (!activeProject.activeGroupId) {
      return activeProject.layers.filter((l) => l.parentId === null);
    }
    return activeProject.layers.filter(
      (l) => l.parentId === activeProject.activeGroupId
    );
  }, [activeProject.layers, activeProject.activeGroupId]);

  const visibleTreeLayers = useMemo(() => {
    const q = layerSearch.trim().toLowerCase();
    return activeProject.layers.filter((l) => {
      if (q && !l.name.toLowerCase().includes(q)) return false;
      if (layerFilter === 'visible' && !l.visible) return false;
      if (layerFilter === 'locked' && !l.locked) return false;
      if (!q && l.parentId) {
        const parent = activeProject.layers.find((p) => p.id === l.parentId);
        if (parent && !parent.expanded) return false;
      }
      return true;
    });
  }, [activeProject.layers, layerSearch, layerFilter]);

  function updateProject(
    projectId: string,
    updater: (p: MockProject) => MockProject
  ) {
    setProjects((prev) =>
      prev.map((p) => (p.id === projectId ? updater(p) : p))
    );
  }

  function updateLayer(layerId: string, patch: Partial<MockLayer>) {
    updateProject(activeProject.id, (p) => ({
      ...p,
      dirty: true,
      layers: p.layers.map((l) => (l.id === layerId ? { ...l, ...patch } : l)),
    }));
  }

  function handleLayerTabClick(layer: MockLayer) {
    if (layer.kind === 'group') {
      updateProject(activeProject.id, (p) => ({
        ...p,
        activeGroupId: layer.id,
        activeLayerId:
          p.layers.find((c) => c.parentId === layer.id)?.id ?? layer.id,
      }));
      setLayerPopoverId(null);
      return;
    }
    if (activeProject.activeLayerId === layer.id) {
      setLayerPopoverId((cur) => (cur === layer.id ? null : layer.id));
    } else {
      updateProject(activeProject.id, (p) => ({
        ...p,
        activeLayerId: layer.id,
      }));
      setLayerPopoverId(null);
    }
  }

  function addNewLayer(kind: 'raster' | 'group' = 'raster') {
    const newId = `l-${Date.now()}`;
    const count = activeProject.layers.length + 1;
    const nextLayer: MockLayer = {
      id: newId,
      name:
        kind === 'group'
          ? `Grupo ${count}`
          : flipbookMode
          ? `Hoja ${count}`
          : `Capa ${count}`,
      kind,
      parentId: kind === 'group' ? null : activeProject.activeGroupId,
      visible: true,
      locked: false,
      clipping: false,
      opacity: 1,
      blendMode: 'Normal',
      hold: 1,
      expanded: true,
      thumbTint: activeHex,
      previewKind: 'blank',
    };
    updateProject(activeProject.id, (p) => ({
      ...p,
      dirty: true,
      activeLayerId: newId,
      layers: [nextLayer, ...p.layers],
    }));
    setLayerPopoverId(null);
  }

  function duplicateLayer(layerId: string) {
    const target = activeProject.layers.find((l) => l.id === layerId);
    if (!target) return;
    const copyId = `l-copy-${Date.now()}`;
    const srcBuf = getOrCreateLayerBuffer(layerId);
    const dstBuf = getOrCreateLayerBuffer(copyId);
    dstBuf.getContext('2d')?.drawImage(srcBuf, 0, 0);

    const copy: MockLayer = {
      ...target,
      id: copyId,
      name: `${target.name} copia`,
    };
    updateProject(activeProject.id, (p) => {
      const idx = p.layers.findIndex((l) => l.id === layerId);
      const next = [...p.layers];
      next.splice(idx, 0, copy);
      return { ...p, dirty: true, activeLayerId: copyId, layers: next };
    });
    setLayerPopoverId(null);
  }

  function deleteLayer(layerId: string) {
    if (activeProject.layers.length <= 1) return;
    updateProject(activeProject.id, (p) => {
      const remaining = p.layers.filter((l) => l.id !== layerId);
      return {
        ...p,
        dirty: true,
        activeLayerId:
          p.activeLayerId === layerId ? remaining[0].id : p.activeLayerId,
        layers: remaining,
      };
    });
    setLayerPopoverId(null);
  }

  function moveLayer(layerId: string, dir: -1 | 1) {
    updateProject(activeProject.id, (p) => {
      const idx = p.layers.findIndex((l) => l.id === layerId);
      const targetIdx = idx + dir;
      if (idx < 0 || targetIdx < 0 || targetIdx >= p.layers.length) return p;
      const copy = [...p.layers];
      const [item] = copy.splice(idx, 1);
      copy.splice(targetIdx, 0, item);
      return { ...p, dirty: true, layers: copy };
    });
  }

  function createNewProject() {
    const id = `proj-${Date.now()}`;
    const num = projects.length + 1;
    const proj: MockProject = {
      id,
      name: `Boceto_${num}.canvas`,
      category: 'Personajes',
      pinned: false,
      modified: 'Ahora',
      sizeKB: 128,
      paperColor: '#F6F4EE',
      showPaper: true,
      dirty: true,
      activeLayerId: `${id}-l1`,
      activeGroupId: null,
      layers: [
        {
          id: `${id}-l1`,
          name: 'Hoja 1 · Boceto',
          kind: 'raster',
          parentId: null,
          visible: true,
          locked: false,
          clipping: false,
          opacity: 1,
          blendMode: 'Normal',
          hold: 1,
          expanded: true,
          thumbTint: '#18181B',
          previewKind: 'blank',
        },
        {
          id: `${id}-l2`,
          name: 'Hoja 2 · Tinta',
          kind: 'raster',
          parentId: null,
          visible: true,
          locked: false,
          clipping: false,
          opacity: 1,
          blendMode: 'Normal',
          hold: 1,
          expanded: true,
          thumbTint: '#18181B',
          previewKind: 'blank',
        },
      ],
    };
    setProjects((prev) => [proj, ...prev]);
    setActiveProjectId(id);
    setLayerPopoverId(null);
  }

  function moveProjectVirtualOrder(projectId: string, dir: -1 | 1) {
    setProjects((prev) => {
      const idx = prev.findIndex((p) => p.id === projectId);
      const nextIdx = idx + dir;
      if (idx < 0 || nextIdx < 0 || nextIdx >= prev.length) return prev;
      const copy = [...prev];
      const [item] = copy.splice(idx, 1);
      copy.splice(nextIdx, 0, item);
      return copy;
    });
  }

  function pushColorHistory(hex: string) {
    setColorHistory((prev) => [hex, ...prev.filter((c) => c !== hex)].slice(0, 12));
  }

  function getCanvasCoords(
    e: React.PointerEvent<HTMLCanvasElement>,
    mirrored: boolean
  ) {
    const cvs = e.currentTarget;
    const rect = cvs.getBoundingClientRect();
    let x = ((e.clientX - rect.left) / rect.width) * cvs.width;
    const y = ((e.clientY - rect.top) / rect.height) * cvs.height;
    if (mirrored) x = cvs.width - x;
    return { x, y };
  }

  function constrainPoint(pt: { x: number; y: number }) {
    if (ruler === 'linear' || ruler === 'parallel') {
      return { x: pt.x, y: 240 };
    }
    if (ruler === 'ellipse') {
      const cx = 360;
      const cy = 240;
      const a = Math.atan2(pt.y - cy, pt.x - cx);
      return { x: cx + Math.cos(a) * 180, y: cy + Math.sin(a) * 110 };
    }
    return pt;
  }

  function handlePanePointerDown(
    pane: 'primary' | 'split',
    project: MockProject,
    mirrored: boolean,
    e: React.PointerEvent<HTMLCanvasElement>
  ) {
    if (eyedropperMode) {
      setEyedropperMode(false);
      return;
    }
    const targetLayer = project.layers.find((l) => l.id === project.activeLayerId);
    if (!targetLayer || targetLayer.locked || targetLayer.kind === 'group') return;
    setLayerPopoverId(null);
    e.currentTarget.setPointerCapture(e.pointerId);
    drawingPaneRef.current = pane;
    lastPtRef.current = constrainPoint(getCanvasCoords(e, mirrored));
    if (!eraserMode) pushColorHistory(activeHex);
  }

  function handlePanePointerMove(
    pane: 'primary' | 'split',
    project: MockProject,
    mirrored: boolean,
    e: React.PointerEvent<HTMLCanvasElement>
  ) {
    if (drawingPaneRef.current !== pane || !lastPtRef.current) return;
    const buf = getOrCreateLayerBuffer(project.activeLayerId);
    const ctx = buf.getContext('2d');
    if (!ctx) return;

    const nextPt = constrainPoint(getCanvasCoords(e, mirrored));
    const prevPt = lastPtRef.current;

    ctx.save();
    ctx.lineCap = 'round';
    ctx.lineJoin = 'round';
    ctx.lineWidth = Math.max(1.5, brushSize * 0.45);
    ctx.globalAlpha = (colorOpacity / 100) * (colorFlow / 100);
    if (eraserMode) {
      ctx.globalCompositeOperation = 'destination-out';
      ctx.strokeStyle = '#000000';
    } else {
      ctx.globalCompositeOperation = 'source-over';
      ctx.strokeStyle = activeHex;
    }
    ctx.beginPath();
    ctx.moveTo(prevPt.x, prevPt.y);
    ctx.lineTo(nextPt.x, nextPt.y);
    ctx.stroke();

    if (ruler === 'symmetry') {
      ctx.beginPath();
      ctx.moveTo(720 - prevPt.x, prevPt.y);
      ctx.lineTo(720 - nextPt.x, nextPt.y);
      ctx.stroke();
    }
    ctx.restore();

    lastPtRef.current = nextPt;
    syncVisibleCanvases();
  }

  function handlePanePointerUp() {
    drawingPaneRef.current = null;
    lastPtRef.current = null;
  }

  function handleMixPointer(e: React.PointerEvent<HTMLCanvasElement>, down: boolean) {
    const pad = mixCanvasRef.current;
    if (!pad) return;
    const rect = pad.getBoundingClientRect();
    const x = ((e.clientX - rect.left) / rect.width) * pad.width;
    const y = ((e.clientY - rect.top) / rect.height) * pad.height;
    const ctx = pad.getContext('2d');
    if (!ctx) return;

    if (e.button === 2 || e.altKey) {
      const px = ctx.getImageData(
        Math.min(pad.width - 1, Math.max(0, Math.round(x))),
        Math.min(pad.height - 1, Math.max(0, Math.round(y))),
        1,
        1
      ).data;
      const picked = `#${px[0].toString(16).padStart(2, '0')}${px[1]
        .toString(16)
        .padStart(2, '0')}${px[2].toString(16).padStart(2, '0')}`.toUpperCase();
      pushColorHistory(picked);
      return;
    }

    if (down) isMixingRef.current = true;
    if (!isMixingRef.current) return;

    ctx.save();
    ctx.globalAlpha = 0.42;
    ctx.fillStyle = activeHex;
    ctx.beginPath();
    ctx.arc(x, y, 11, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  }

  const activeGroupObj = activeProject.activeGroupId
    ? activeProject.layers.find((l) => l.id === activeProject.activeGroupId)
    : null;

  return (
    <div
      className="h-screen w-screen flex overflow-hidden"
      style={{ backgroundColor: theme.bg, color: theme.text }}
    >
      {/* ===================================================================== */}
      {/* IZQUIERDA: PROYECTOS ESTILO ARC + OBSIDIAN (COLAPSABLE TIPO BLENDER)  */}
      {/* ===================================================================== */}
      {!zenMode &&
        (showArcSidebar ? (
          <aside
            className="w-64 border-r flex flex-col shrink-0"
            style={{ backgroundColor: theme.panel, borderColor: theme.border }}
          >
            <div
              className="h-10 px-3 border-b flex items-center justify-between shrink-0"
              style={{ borderColor: theme.border }}
            >
              <div className="min-w-0">
                <div className="text-xs font-semibold truncate">
                  Espacio de Proyectos
                </div>
              </div>
              <button
                onClick={() => setShowArcSidebar(false)}
                className="p-1.5 rounded hover:bg-black/15 cursor-pointer"
                title="Colapsar proyectos"
              >
                <PanelLeftClose className="w-4 h-4 opacity-75" />
              </button>
            </div>

            <div className="p-2.5 space-y-2.5 flex-1 overflow-y-auto">
              <div className="flex gap-1.5">
                <div className="relative flex-1">
                  <Search className="w-3.5 h-3.5 absolute left-2 top-2 opacity-50" />
                  <input
                    value={vaultSearch}
                    onChange={(e) => setVaultSearch(e.target.value)}
                    placeholder="Filtrar proyectos..."
                    className="w-full pl-7 pr-2 py-1.5 rounded-md text-xs border outline-none"
                    style={{
                      backgroundColor: theme.surface,
                      borderColor: theme.border,
                      color: theme.text,
                    }}
                  />
                </div>
                <button
                  onClick={createNewProject}
                  className="px-2 rounded-md text-white cursor-pointer shrink-0"
                  style={{ backgroundColor: theme.accent }}
                  title="Nuevo proyecto"
                >
                  <Plus className="w-3.5 h-3.5" />
                </button>
              </div>

              {pinnedProjects.length > 0 && (
                <div className="space-y-1">
                  <div
                    className="text-[10px] font-semibold px-1"
                    style={{ color: theme.muted }}
                  >
                    Fijados al principio
                  </div>
                  <div className="grid grid-cols-2 gap-1.5">
                    {pinnedProjects.map((p) => {
                      const isAct = p.id === activeProject.id;
                      const isSplit = p.id === splitProjectId;
                      return (
                        <div
                          key={p.id}
                          onClick={() => {
                            setActiveProjectId(p.id);
                            setLayerPopoverId(null);
                          }}
                          className="p-2 rounded-lg border cursor-pointer transition-colors"
                          style={{
                            backgroundColor: isAct ? theme.accentSoft : theme.surface,
                            borderColor: isAct
                              ? theme.accent
                              : isSplit
                              ? '#0284C7'
                              : theme.border,
                          }}
                        >
                          <div className="flex items-center justify-between gap-1">
                            <span className="text-[11px] font-medium truncate">
                              {p.name.replace('.canvas', '')}
                            </span>
                            <button
                              onClick={(e) => {
                                e.stopPropagation();
                                updateProject(p.id, (cur) => ({
                                  ...cur,
                                  pinned: !cur.pinned,
                                }));
                              }}
                              className="opacity-60 hover:opacity-100 shrink-0"
                              title="Desfijar"
                            >
                              <PinOff className="w-2.5 h-2.5" />
                            </button>
                          </div>
                          <div className="flex items-center justify-between mt-1">
                            <span
                              className="text-[10px] truncate"
                              style={{ color: theme.muted }}
                            >
                              {p.layers.length} hojas
                            </span>
                            <button
                              onClick={(e) => {
                                e.stopPropagation();
                                setSplitProjectId((cur) =>
                                  cur === p.id ? null : p.id
                                );
                              }}
                              className="opacity-70 hover:opacity-100"
                              title="Vista dividida / duplicada"
                            >
                              <Columns2 className="w-3 h-3" />
                            </button>
                          </div>
                        </div>
                      );
                    })}
                  </div>
                </div>
              )}

              <div className="h-px" style={{ backgroundColor: theme.border }} />

              {CATEGORIES.map((cat) => {
                const catItems = filteredProjects.filter((p) => p.category === cat);
                if (catItems.length === 0) return null;
                return (
                  <div key={cat} className="space-y-1">
                    <div className="flex items-center justify-between px-1">
                      <span
                        className="text-[11px] font-semibold"
                        style={{ color: theme.muted }}
                      >
                        {cat}
                      </span>
                      <span
                        className="text-[10px] font-mono-tabular"
                        style={{ color: theme.muted }}
                      >
                        {catItems.length}
                      </span>
                    </div>

                    {catItems.map((p) => {
                      const isAct = p.id === activeProject.id;
                      const isSplit = p.id === splitProjectId;
                      return (
                        <div
                          key={p.id}
                          onClick={() => {
                            setActiveProjectId(p.id);
                            setLayerPopoverId(null);
                          }}
                          className="px-2 py-1.5 rounded-md border flex items-center gap-1.5 cursor-pointer transition-colors"
                          style={{
                            backgroundColor: isAct ? theme.accentSoft : theme.surface,
                            borderColor: isAct
                              ? theme.accent
                              : isSplit
                              ? '#0284C7'
                              : 'transparent',
                          }}
                        >
                          <div className="flex-1 min-w-0">
                            <div className="text-xs font-medium truncate">
                              {p.name.replace('.canvas', '')}
                              {p.dirty ? ' *' : ''}
                            </div>
                            <div
                              className="text-[10px] font-mono-tabular truncate"
                              style={{ color: theme.muted }}
                            >
                              {isAct
                                ? 'Vista 1'
                                : isSplit
                                ? 'Vista 2'
                                : p.modified}
                            </div>
                          </div>

                          <div className="flex items-center gap-0.5 shrink-0">
                            <button
                              onClick={(e) => {
                                e.stopPropagation();
                                moveProjectVirtualOrder(p.id, -1);
                              }}
                              className="px-1 text-[10px] opacity-55 hover:opacity-100"
                              title="Subir en espacio virtual"
                            >
                              ↑
                            </button>
                            <button
                              onClick={(e) => {
                                e.stopPropagation();
                                updateProject(p.id, (cur) => ({
                                  ...cur,
                                  pinned: !cur.pinned,
                                }));
                              }}
                              className="p-1 opacity-60 hover:opacity-100"
                              title={p.pinned ? 'Quitar pin' : 'Apuntar al principio'}
                            >
                              {p.pinned ? (
                                <PinOff className="w-3 h-3" />
                              ) : (
                                <Pin className="w-3 h-3" />
                              )}
                            </button>
                            <button
                              onClick={(e) => {
                                e.stopPropagation();
                                setSplitProjectId((cur) =>
                                  cur === p.id ? null : p.id
                                );
                              }}
                              className="p-1 opacity-70 hover:opacity-100"
                              style={{
                                color: isSplit ? '#38BDF8' : theme.text,
                              }}
                              title="Vista dividida / duplicada"
                            >
                              <Columns2 className="w-3 h-3" />
                            </button>
                          </div>
                        </div>
                      );
                    })}
                  </div>
                );
              })}
            </div>
          </aside>
        ) : (
          /* Pestaña lateral colapsada estilo Blender */
          <button
            onClick={() => setShowArcSidebar(true)}
            className="w-7 border-r flex flex-col items-center justify-center gap-2 shrink-0 cursor-pointer hover:opacity-90"
            style={{ backgroundColor: theme.panel, borderColor: theme.border }}
            title="Expandir proyectos"
          >
            <PanelLeftOpen className="w-3.5 h-3.5" />
            <span
              className="text-[10px] font-medium tracking-wider"
              style={{ writingMode: 'vertical-rl', transform: 'rotate(180deg)' }}
            >
              Proyectos
            </span>
          </button>
        ))}

      {/* ===================================================================== */}
      {/* ÁREA PRINCIPAL: UTILIDADES + PESTAÑAS OBSIDIAN DE CAPAS/HOJAS + LIENZO*/}
      {/* ===================================================================== */}
      <div className="flex-1 flex flex-col min-w-0">
        {/* ================================================================= */}
        {/* PESTAÑAS ESTILO OBSIDIAN (CAPAS UNIFICADAS CON HOJAS DE FLIPBOOK) */}
        {/* Referencia exacta: imagen_73b2b881.png                             */}
        {/* ================================================================= */}
        {!zenMode && (
          <div
            className="pt-1.5 px-2 flex items-end gap-1 border-b shrink-0 relative z-30"
            style={{
              backgroundColor: theme.tabStripBg,
              borderColor: theme.border,
            }}
          >
            {/* Breadcrumb compacto cuando estás dentro de un grupo */}
            {activeGroupObj ? (
              <div
                className="h-8 px-2 flex items-center gap-1 text-xs shrink-0 mb-0.5"
                style={{ color: theme.muted }}
              >
                <button
                  onClick={() => {
                    updateProject(activeProject.id, (p) => ({
                      ...p,
                      activeGroupId: null,
                    }));
                    setLayerPopoverId(null);
                  }}
                  className="underline hover:opacity-100 cursor-pointer"
                >
                  Hojas
                </button>
                <ChevronRight className="w-3 h-3" />
                <span className="font-semibold" style={{ color: theme.text }}>
                  {activeGroupObj.name}
                </span>
              </div>
            ) : (
              <div
                className="h-8 px-2 flex items-center gap-1.5 text-[11px] font-semibold shrink-0"
                style={{ color: theme.muted }}
              >
                <Layers className="w-3.5 h-3.5" style={{ color: theme.accent }} />
              </div>
            )}

            {/* Tira de pestañas estilo Obsidian: pestaña activa conectada abajo al lienzo */}
            <div className="flex-1 flex items-end overflow-x-auto no-scrollbar">
              {visibleTopLayerTabs.map((layer, idx) => {
                const isAct = layer.id === activeProject.activeLayerId;
                const isPopOpen = layerPopoverId === layer.id;
                const nextLayer = visibleTopLayerTabs[idx + 1];
                const nextIsAct = nextLayer?.id === activeProject.activeLayerId;

                return (
                  <div key={layer.id} className="relative flex items-end shrink-0">
                    <div
                      onClick={() => handleLayerTabClick(layer)}
                      onDoubleClick={(e) => {
                        e.stopPropagation();
                        setRenamingLayerId(layer.id);
                      }}
                      className="h-8 px-3 flex items-center gap-2 cursor-pointer transition-colors relative"
                      style={{
                        backgroundColor: isAct ? theme.bg : 'transparent',
                        color: isAct ? theme.text : theme.muted,
                        borderTopLeftRadius: isAct ? '8px' : '0px',
                        borderTopRightRadius: isAct ? '8px' : '0px',
                        borderTop: isAct ? `1px solid ${theme.border}` : '1px solid transparent',
                        borderLeft: isAct ? `1px solid ${theme.border}` : '1px solid transparent',
                        borderRight: isAct ? `1px solid ${theme.border}` : '1px solid transparent',
                        marginBottom: isAct ? '-1px' : '0px',
                        paddingBottom: isAct ? '1px' : '0px',
                        opacity: layer.visible ? 1 : 0.48,
                      }}
                    >
                      <LayerThumbPreview
                        layer={layer}
                        paperColor={activeProject.paperColor}
                      />

                      {renamingLayerId === layer.id ? (
                        <input
                          autoFocus
                          value={layer.name}
                          onChange={(e) =>
                            updateLayer(layer.id, { name: e.target.value })
                          }
                          onBlur={() => setRenamingLayerId(null)}
                          onKeyDown={(e) => {
                            if (e.key === 'Enter') setRenamingLayerId(null);
                          }}
                          onClick={(e) => e.stopPropagation()}
                          className="w-24 px-1 py-0.5 rounded text-xs bg-black/30 outline-none border"
                          style={{ borderColor: theme.accent, color: theme.text }}
                        />
                      ) : (
                        <span className="text-xs font-medium whitespace-nowrap max-w-[140px] truncate">
                          {layer.clipping ? '↳ ' : ''}
                          {layer.kind === 'group' ? '📁 ' : ''}
                          {layer.name}
                        </span>
                      )}

                      {flipbookMode && layer.kind === 'raster' && (
                        <span
                          className="text-[10px] font-mono-tabular opacity-75"
                          title="Exposición / Hold"
                        >
                          {layer.hold}f
                        </span>
                      )}

                      {layer.locked && <Lock className="w-3 h-3 text-amber-400" />}

                      <button
                        onClick={(e) => {
                          e.stopPropagation();
                          updateLayer(layer.id, { visible: !layer.visible });
                        }}
                        className="p-0.5 rounded hover:bg-black/20"
                        title={layer.visible ? 'Ocultar hoja/capa' : 'Mostrar hoja/capa'}
                      >
                        {layer.visible ? (
                          <Eye className="w-3 h-3 opacity-75" />
                        ) : (
                          <EyeOff className="w-3 h-3 opacity-35" />
                        )}
                      </button>

                      {isAct && (
                        <ChevronDown
                          className={`w-3 h-3 opacity-70 transition-transform ${
                            isPopOpen ? 'rotate-180' : ''
                          }`}
                        />
                      )}
                    </div>

                    {/* Separador vertical sutil entre pestañas inactivas (como Obsidian) */}
                    {!isAct && !nextIsAct && (
                      <div
                        className="w-px h-4 mb-2 shrink-0"
                        style={{ backgroundColor: theme.border }}
                      />
                    )}

                    {/* Popover contextual debajo de la pestaña activa */}
                    {isPopOpen && (
                      <div
                        className="absolute left-0 top-9 w-72 rounded-xl border shadow-2xl p-3.5 space-y-2.5 z-50"
                        style={{
                          backgroundColor: theme.panel,
                          borderColor: theme.border,
                        }}
                        onClick={(e) => e.stopPropagation()}
                      >
                        <div className="flex items-center justify-between">
                          <span className="text-xs font-semibold">
                            Ajustes de hoja / capa
                          </span>
                          <button
                            onClick={() => setLayerPopoverId(null)}
                            className="opacity-60 hover:opacity-100 cursor-pointer"
                          >
                            <X className="w-3.5 h-3.5" />
                          </button>
                        </div>

                        <input
                          value={layer.name}
                          onChange={(e) =>
                            updateLayer(layer.id, { name: e.target.value })
                          }
                          className="w-full px-2.5 py-1.5 rounded-md text-xs border outline-none font-medium"
                          style={{
                            backgroundColor: theme.surface,
                            borderColor: theme.border,
                            color: theme.text,
                          }}
                        />

                        <div>
                          <div className="flex justify-between text-[11px] mb-0.5">
                            <span style={{ color: theme.muted }}>Opacidad</span>
                            <span className="font-mono-tabular">
                              {Math.round(layer.opacity * 100)}%
                            </span>
                          </div>
                          <input
                            type="range"
                            min={0}
                            max={100}
                            value={Math.round(layer.opacity * 100)}
                            onChange={(e) =>
                              updateLayer(layer.id, {
                                opacity: Number(e.target.value) / 100,
                              })
                            }
                            className="w-full"
                          />
                        </div>

                        {/* Duración / Hold integrada en la misma capa (fusión con Frames!) */}
                        <div>
                          <div className="flex justify-between text-[11px] mb-0.5">
                            <span style={{ color: theme.muted }}>
                              Duración al animar (Hold)
                            </span>
                            <span className="font-mono-tabular">{layer.hold} frames</span>
                          </div>
                          <input
                            type="range"
                            min={1}
                            max={8}
                            value={layer.hold}
                            onChange={(e) =>
                              updateLayer(layer.id, { hold: Number(e.target.value) })
                            }
                            className="w-full"
                          />
                        </div>

                        <div className="flex gap-1">
                          {(['Normal', 'Multiply', 'Add'] as BlendMode[]).map((bm) => (
                            <button
                              key={bm}
                              onClick={() =>
                                updateLayer(layer.id, { blendMode: bm })
                              }
                              className="flex-1 py-1 rounded text-[11px] font-medium border cursor-pointer"
                              style={{
                                backgroundColor:
                                  layer.blendMode === bm
                                    ? theme.accent
                                    : theme.surface,
                                borderColor: theme.border,
                                color:
                                  layer.blendMode === bm ? '#FFFFFF' : theme.text,
                              }}
                            >
                              {bm}
                            </button>
                          ))}
                        </div>

                        <div
                          className="grid grid-cols-2 gap-1.5 pt-1 border-t"
                          style={{ borderColor: theme.border }}
                        >
                          <button
                            onClick={() =>
                              updateLayer(layer.id, { clipping: !layer.clipping })
                            }
                            className="px-2 py-1.5 rounded text-[11px] border text-left cursor-pointer"
                            style={{
                              backgroundColor: layer.clipping
                                ? theme.accentSoft
                                : theme.surface,
                              borderColor: layer.clipping
                                ? theme.accent
                                : theme.border,
                            }}
                          >
                            ↳ Máscara recorte
                          </button>
                          <button
                            onClick={() =>
                              updateLayer(layer.id, { locked: !layer.locked })
                            }
                            className="px-2 py-1.5 rounded text-[11px] border text-left flex items-center gap-1.5 cursor-pointer"
                            style={{
                              backgroundColor: theme.surface,
                              borderColor: theme.border,
                            }}
                          >
                            {layer.locked ? (
                              <Lock className="w-3 h-3 text-amber-400" />
                            ) : (
                              <Unlock className="w-3 h-3 opacity-60" />
                            )}
                            {layer.locked ? 'Bloqueada' : 'Bloquear'}
                          </button>
                          <button
                            onClick={() => duplicateLayer(layer.id)}
                            className="px-2 py-1.5 rounded text-[11px] border text-left flex items-center gap-1.5 cursor-pointer"
                            style={{
                              backgroundColor: theme.surface,
                              borderColor: theme.border,
                            }}
                          >
                            <Copy className="w-3 h-3" />
                            Duplicar hoja
                          </button>
                          <button
                            onClick={() => deleteLayer(layer.id)}
                            className="px-2 py-1.5 rounded text-[11px] border text-left flex items-center gap-1.5 text-rose-400 cursor-pointer"
                            style={{
                              backgroundColor: theme.surface,
                              borderColor: theme.border,
                            }}
                          >
                            <Trash2 className="w-3 h-3" />
                            Eliminar
                          </button>
                        </div>

                        <div
                          className="flex items-center justify-between pt-2 border-t text-xs"
                          style={{ borderColor: theme.border }}
                        >
                          <span>Papel de fondo</span>
                          <button
                            onClick={() =>
                              updateProject(activeProject.id, (p) => ({
                                ...p,
                                showPaper: !p.showPaper,
                              }))
                            }
                            className="w-10 h-5 rounded-full relative cursor-pointer"
                            style={{
                              backgroundColor: activeProject.showPaper
                                ? theme.accent
                                : theme.surface,
                            }}
                          >
                            <span
                              className="w-4 h-4 rounded-full bg-white absolute top-0.5 transition-all"
                              style={{
                                left: activeProject.showPaper ? '22px' : '2px',
                              }}
                            />
                          </button>
                        </div>
                      </div>
                    )}
                  </div>
                );
              })}

              {/* Botón + pegado a la última pestaña exactamente como Obsidian */}
              <button
                onClick={() => addNewLayer('raster')}
                className="h-8 px-2.5 flex items-center justify-center opacity-70 hover:opacity-100 cursor-pointer shrink-0"
                title={flipbookMode ? 'Nueva hoja de bloc' : 'Nueva capa'}
              >
                <Plus className="w-4 h-4" />
              </button>
            </div>

            {/* Controles unificados de Flipbook (pasar hojas) + Árbol */}
            <div className="h-8 flex items-center gap-1.5 shrink-0 pb-0.5">
              <button
                onClick={() => {
                  setFlipbookMode((f) => !f);
                  setIsPlayingFlipbook(false);
                }}
                className="px-2 py-1 rounded text-[11px] font-medium border flex items-center gap-1 cursor-pointer"
                style={{
                  backgroundColor: flipbookMode ? theme.accentSoft : theme.surface,
                  borderColor: flipbookMode ? theme.accent : theme.border,
                }}
                title="Alternar entre composición de capas y modo pasar hojas (animación)"
              >
                <Film className="w-3 h-3" />
                {flipbookMode ? 'Flipbook: ON' : 'Flipbook'}
              </button>

              {flipbookMode && (
                <>
                  <button
                    onClick={() => setIsPlayingFlipbook((p) => !p)}
                    className="px-2 py-1 rounded text-[11px] font-medium text-white flex items-center gap-1 cursor-pointer"
                    style={{ backgroundColor: theme.accent }}
                  >
                    {isPlayingFlipbook ? (
                      <Pause className="w-3 h-3" />
                    ) : (
                      <Play className="w-3 h-3" />
                    )}
                    {isPlayingFlipbook ? 'Pausa' : 'Play'}
                  </button>
                  <button
                    onClick={() => setOnionSkin((o) => !o)}
                    className="px-2 py-1 rounded text-[11px] border cursor-pointer"
                    style={{
                      backgroundColor: onionSkin ? theme.accentSoft : theme.surface,
                      borderColor: onionSkin ? theme.accent : theme.border,
                    }}
                  >
                    Cebolla
                  </button>
                  <button
                    onClick={() =>
                      setFps((cur) => (cur === 6 ? 12 : cur === 12 ? 24 : 6))
                    }
                    className="px-1.5 py-1 rounded text-[11px] font-mono-tabular border cursor-pointer"
                    style={{ backgroundColor: theme.surface, borderColor: theme.border }}
                    title="Velocidad de reproducción"
                  >
                    {fps}fps
                  </button>
                </>
              )}

              <button
                onClick={() => setShowLayerTreeDrawer((v) => !v)}
                className="px-2 py-1 rounded text-[11px] border flex items-center gap-1 cursor-pointer"
                style={{
                  backgroundColor: showLayerTreeDrawer
                    ? theme.accentSoft
                    : theme.surface,
                  borderColor: showLayerTreeDrawer ? theme.accent : theme.border,
                }}
              >
                <SlidersHorizontal className="w-3 h-3" />
                Árbol
              </button>

              <div className="h-4 w-px mx-0.5" style={{ backgroundColor: theme.border }} />

              <button
                onClick={() =>
                  setSplitProjectId((cur) => (cur ? null : activeProject.id))
                }
                className="p-1.5 rounded border cursor-pointer"
                style={{
                  backgroundColor: splitProjectId ? theme.accentSoft : theme.surface,
                  borderColor: splitProjectId ? theme.accent : theme.border,
                }}
                title={splitProjectId ? 'Cerrar doble vista' : 'Vista duplicada'}
              >
                <Columns2 className="w-3.5 h-3.5" />
              </button>

              <button
                onClick={() =>
                  setThemeId((cur) =>
                    cur === 'obsidian' ? 'slate' : cur === 'slate' ? 'paper' : 'obsidian'
                  )
                }
                className="px-2 py-1 rounded text-[11px] border whitespace-nowrap cursor-pointer"
                style={{ backgroundColor: theme.surface, borderColor: theme.border }}
                title="Cambiar tema"
              >
                {theme.name}
              </button>

              <button
                onClick={() => setZenMode(true)}
                className="p-1.5 rounded border cursor-pointer"
                style={{ backgroundColor: theme.surface, borderColor: theme.border }}
                title="Modo concentración (Zen)"
              >
                <Maximize2 className="w-3.5 h-3.5" />
              </button>

              <button
                onClick={() => setShowNotesModal(true)}
                className="px-2 py-1 rounded text-[11px] font-medium text-white cursor-pointer"
                style={{ backgroundColor: theme.accent }}
              >
                Info
              </button>
            </div>
          </div>
        )}

        {/* ZONA INFERIOR: DOCK COLAPSABLE ESTILO BLENDER + LIENZO LIMPIO SIN BARRA SECUNDARIA */}
        <div className="flex-1 flex min-h-0 relative">
          {/* DOCK PINTURA Y PINCEL (COLAPSABLE ESTILO BLENDER N-PANEL) */}
          {!zenMode &&
            (showArtistDock ? (
              <aside
                className="w-60 border-r p-2.5 overflow-y-auto shrink-0 space-y-2"
                style={{ backgroundColor: theme.panel, borderColor: theme.border }}
              >
                <div className="flex items-center justify-between px-1 pb-1">
                  <div className="flex items-center gap-1.5 text-xs font-semibold">
                    <Palette className="w-3.5 h-3.5" style={{ color: theme.accent }} />
                    <span>Estudio</span>
                  </div>
                  <button
                    onClick={() => setShowArtistDock(false)}
                    className="p-1 rounded hover:bg-black/15 cursor-pointer"
                    title="Colapsar panel de pintura y pincel"
                  >
                    <PanelLeftClose className="w-3.5 h-3.5 opacity-75" />
                  </button>
                </div>

                {/* Sección Blender 1: Color, Opacidad y Flujo */}
                <BlenderSection
                  title="Pintura y Pigmento"
                  open={secColorOpen}
                  onToggle={() => setSecColorOpen((v) => !v)}
                  theme={theme}
                  rightSlot={
                    <button
                      onClick={() => setEyedropperMode((m) => !m)}
                      className="px-1.5 py-0.5 rounded text-[10px] border flex items-center gap-1 cursor-pointer"
                      style={{
                        backgroundColor: eyedropperMode ? theme.accent : theme.surface,
                        borderColor: theme.border,
                        color: eyedropperMode ? '#FFFFFF' : theme.text,
                      }}
                    >
                      <Pipette className="w-2.5 h-2.5" />
                      Gotero
                    </button>
                  }
                >
                  <div className="flex gap-2 items-start">
                    <div className="space-y-1.5 shrink-0">
                      <div
                        className="w-20 h-20 rounded-md border relative cursor-crosshair overflow-hidden"
                        style={{
                          borderColor: theme.border,
                          background: `linear-gradient(to top, #000, transparent), linear-gradient(to right, #fff, hsl(${hue}, 100%, 50%))`,
                        }}
                        onMouseDown={(e) => {
                          const r = e.currentTarget.getBoundingClientRect();
                          setSat(
                            Math.min(1, Math.max(0, (e.clientX - r.left) / r.width))
                          );
                          setVal(
                            1 -
                              Math.min(
                                1,
                                Math.max(0, (e.clientY - r.top) / r.height)
                              )
                          );
                        }}
                      >
                        <div
                          className="w-3 h-3 rounded-full border-2 border-white shadow absolute -translate-x-1/2 -translate-y-1/2 pointer-events-none"
                          style={{
                            left: `${sat * 100}%`,
                            top: `${(1 - val) * 100}%`,
                          }}
                        />
                      </div>
                      <input
                        type="range"
                        min={0}
                        max={359}
                        value={hue}
                        onChange={(e) => setHue(Number(e.target.value))}
                        className="w-20"
                        aria-label="Matiz"
                      />
                    </div>

                    <div className="flex-1 space-y-1.5">
                      <div
                        className="h-6 rounded border flex items-center justify-center text-[10px] font-mono-tabular font-semibold"
                        style={{
                          backgroundColor: activeHex,
                          borderColor: theme.border,
                          color: val < 0.55 ? '#FFFFFF' : '#111827',
                        }}
                      >
                        {activeHex}
                      </div>
                      <div>
                        <div className="flex justify-between text-[10px]">
                          <span style={{ color: theme.muted }}>Opacidad</span>
                          <span className="font-mono-tabular">{colorOpacity}%</span>
                        </div>
                        <input
                          type="range"
                          min={5}
                          max={100}
                          value={colorOpacity}
                          onChange={(e) => setColorOpacity(Number(e.target.value))}
                          className="w-full"
                        />
                      </div>
                      <div>
                        <div className="flex justify-between text-[10px]">
                          <span style={{ color: theme.muted }}>Flujo</span>
                          <span className="font-mono-tabular">{colorFlow}%</span>
                        </div>
                        <input
                          type="range"
                          min={5}
                          max={100}
                          value={colorFlow}
                          onChange={(e) => setColorFlow(Number(e.target.value))}
                          className="w-full"
                        />
                      </div>
                    </div>
                  </div>

                  <div className="grid grid-cols-6 gap-1">
                    {colorHistory.map((hex) => (
                      <button
                        key={hex}
                        onClick={() => setHue(210)}
                        className="h-4.5 rounded border cursor-pointer"
                        style={{
                          backgroundColor: hex,
                          borderColor: activeHex === hex ? '#FFFFFF' : theme.border,
                        }}
                        title={hex}
                      />
                    ))}
                  </div>
                </BlenderSection>

                {/* Sección Blender 2: Godet de Mezcla */}
                <BlenderSection
                  title="Godet de Mezcla"
                  open={secGodetOpen}
                  onToggle={() => setSecGodetOpen((v) => !v)}
                  theme={theme}
                  rightSlot={
                    <button
                      onClick={() => {
                        const pad = mixCanvasRef.current;
                        if (!pad) return;
                        const ctx = pad.getContext('2d');
                        if (!ctx) return;
                        ctx.fillStyle = '#2A2C34';
                        ctx.fillRect(0, 0, pad.width, pad.height);
                      }}
                      className="text-[10px] underline opacity-75 hover:opacity-100 cursor-pointer"
                    >
                      Limpiar
                    </button>
                  }
                >
                  <canvas
                    ref={mixCanvasRef}
                    width={220}
                    height={82}
                    onContextMenu={(e) => e.preventDefault()}
                    onPointerDown={(e) => handleMixPointer(e, true)}
                    onPointerMove={(e) => handleMixPointer(e, false)}
                    onPointerUp={() => {
                      isMixingRef.current = false;
                    }}
                    className="w-full h-20 rounded border cursor-crosshair"
                    style={{ borderColor: theme.border }}
                  />
                </BlenderSection>

                {/* Sección Blender 3: Pincel */}
                <BlenderSection
                  title="Herramienta (Pincel)"
                  open={secBrushOpen}
                  onToggle={() => setSecBrushOpen((v) => !v)}
                  theme={theme}
                >
                  <div className="grid grid-cols-2 gap-1.5">
                    {BRUSHES.map((b) => {
                      const selected = !eraserMode && brushId === b.id;
                      return (
                        <button
                          key={b.id}
                          onClick={() => {
                            setBrushId(b.id);
                            setBrushSize(b.size);
                            setBrushHardness(b.hardness);
                            setEraserMode(false);
                          }}
                          className="px-2 py-1.5 rounded text-[11px] font-medium border truncate cursor-pointer"
                          style={{
                            backgroundColor: selected ? theme.accent : theme.panel,
                            borderColor: selected ? theme.accent : theme.border,
                            color: selected ? '#FFFFFF' : theme.text,
                          }}
                        >
                          {b.label}
                        </button>
                      );
                    })}
                  </div>

                  <button
                    onClick={() => setEraserMode((e) => !e)}
                    className="w-full py-1.5 rounded text-xs border flex items-center justify-center gap-1.5 cursor-pointer"
                    style={{
                      backgroundColor: eraserMode ? '#BE185D' : theme.panel,
                      borderColor: eraserMode ? '#BE185D' : theme.border,
                      color: eraserMode ? '#FFFFFF' : theme.text,
                    }}
                  >
                    <Eraser className="w-3.5 h-3.5" />
                    {eraserMode ? 'Borrador activo (E)' : 'Borrador (E)'}
                  </button>

                  <div>
                    <div className="flex justify-between text-[10px]">
                      <span style={{ color: theme.muted }}>Tamaño</span>
                      <span className="font-mono-tabular">{brushSize} px</span>
                    </div>
                    <input
                      type="range"
                      min={2}
                      max={80}
                      value={brushSize}
                      onChange={(e) => setBrushSize(Number(e.target.value))}
                      className="w-full"
                    />
                  </div>
                  <div>
                    <div className="flex justify-between text-[10px]">
                      <span style={{ color: theme.muted }}>Dureza</span>
                      <span className="font-mono-tabular">{brushHardness}%</span>
                    </div>
                    <input
                      type="range"
                      min={5}
                      max={100}
                      value={brushHardness}
                      onChange={(e) => setBrushHardness(Number(e.target.value))}
                      className="w-full"
                    />
                  </div>
                </BlenderSection>
              </aside>
            ) : (
              /* Borde colapsado estilo Blender para Pintura y Pincel */
              <button
                onClick={() => setShowArtistDock(true)}
                className="w-7 border-r flex flex-col items-center justify-center gap-2 shrink-0 cursor-pointer hover:opacity-90"
                style={{ backgroundColor: theme.panel, borderColor: theme.border }}
                title="Expandir Pintura y Pincel"
              >
                <Palette className="w-3.5 h-3.5" style={{ color: theme.accent }} />
                <span
                  className="text-[10px] font-medium tracking-wider"
                  style={{ writingMode: 'vertical-rl', transform: 'rotate(180deg)' }}
                >
                  Pintura y Pincel
                </span>
              </button>
            ))}

          {/* LIENZO TOTALMENTE DESPEJADO (CERO BARRAS INFERIORES) */}
          <div className="flex-1 flex min-w-0 relative">
            {zenMode && (
              <button
                onClick={() => setZenMode(false)}
                className="absolute top-4 right-4 z-30 px-3 py-1.5 rounded-md text-xs border flex items-center gap-1.5 cursor-pointer"
                style={{ backgroundColor: theme.panel, borderColor: theme.border }}
              >
                <Minimize2 className="w-3.5 h-3.5" />
                Salir Zen (Tab)
              </button>
            )}

            {/* Vista Principal */}
            <div className="flex-1 relative flex items-center justify-center p-6 overflow-hidden">
              <div
                className="relative shadow-2xl rounded-sm border transition-transform duration-150"
                style={{
                  width: splitProject ? 'min(560px, 92%)' : 'min(740px, 88%)',
                  aspectRatio: '720 / 480',
                  borderColor: theme.border,
                  backgroundColor: activeProject.showPaper
                    ? activeProject.paperColor
                    : 'transparent',
                  backgroundImage: activeProject.showPaper
                    ? undefined
                    : 'repeating-conic-gradient(#3f3f46 0% 25%, #27272a 0% 50%)',
                  backgroundSize: activeProject.showPaper ? undefined : '18px 18px',
                  transform: `scale(${zoomPrimary / 100}) scaleX(${
                    mirrorPrimary ? -1 : 1
                  })`,
                }}
              >
                <canvas
                  ref={primaryCanvasRef}
                  width={720}
                  height={480}
                  onPointerDown={(e) =>
                    handlePanePointerDown(
                      'primary',
                      activeProject,
                      mirrorPrimary,
                      e
                    )
                  }
                  onPointerMove={(e) =>
                    handlePanePointerMove(
                      'primary',
                      activeProject,
                      mirrorPrimary,
                      e
                    )
                  }
                  onPointerUp={handlePanePointerUp}
                  className="w-full h-full block cursor-crosshair touch-none"
                />

                {ruler !== 'none' && (
                  <svg
                    viewBox="0 0 720 480"
                    className="absolute inset-0 w-full h-full pointer-events-none"
                  >
                    {(ruler === 'linear' || ruler === 'parallel') && (
                      <line
                        x1="0"
                        y1="240"
                        x2="720"
                        y2="240"
                        stroke="#0284C7"
                        strokeWidth="1.5"
                        strokeDasharray="6 4"
                      />
                    )}
                    {ruler === 'ellipse' && (
                      <ellipse
                        cx="360"
                        cy="240"
                        rx="180"
                        ry="110"
                        fill="none"
                        stroke="#F59E0B"
                        strokeWidth="1.6"
                      />
                    )}
                    {ruler === 'symmetry' && (
                      <line
                        x1="360"
                        y1="0"
                        x2="360"
                        y2="480"
                        stroke="#0284C7"
                        strokeWidth="1.8"
                      />
                    )}
                  </svg>
                )}
              </div>

              {/* Título discreto del proyecto sobre el margen vacío arriba a la izquierda */}
              {!zenMode && (
                <div className="absolute top-3 left-4 pointer-events-none select-none z-10">
                  <div
                    className="text-xs font-medium tracking-tight opacity-70"
                    style={{ color: theme.text }}
                  >
                    {activeProject.name.replace('.canvas', '')}
                  </div>
                  <div
                    className="text-[11px] opacity-50"
                    style={{ color: theme.muted }}
                  >
                    {activeLayer?.name}
                    {flipbookMode ? ' · Flipbook' : ''}
                  </div>
                </div>
              )}

              {/* Docker colapsable de Reglas + controles de cámara arriba a la derecha */}
              {!zenMode && (
                <div className="absolute top-3 right-3 z-20 flex flex-col items-end gap-1.5">
                  <div className="flex items-center gap-1.5">
                    <button
                      onClick={() => setRulerDockerOpen((o) => !o)}
                      className="px-2.5 py-1 rounded-md border flex items-center gap-1.5 text-xs cursor-pointer"
                      style={{
                        backgroundColor:
                          ruler !== 'none' || rulerDockerOpen
                            ? theme.accentSoft
                            : theme.panel,
                        borderColor:
                          ruler !== 'none' || rulerDockerOpen
                            ? theme.accent
                            : theme.border,
                      }}
                    >
                      <Ruler className="w-3.5 h-3.5" />
                      <span>
                        {ruler === 'none'
                          ? 'Reglas'
                          : RULERS.find((r) => r.id === ruler)?.label}
                      </span>
                      {rulerDockerOpen ? (
                        <ChevronDown className="w-3 h-3 opacity-75" />
                      ) : (
                        <ChevronRight className="w-3 h-3 opacity-75" />
                      )}
                    </button>

                    <div
                      className="px-2.5 py-1 rounded-md border flex items-center gap-2 text-xs font-mono-tabular"
                      style={{
                        backgroundColor: theme.panel,
                        borderColor: theme.border,
                      }}
                    >
                      <button
                        onClick={() => setMirrorPrimary((m) => !m)}
                        className="opacity-80 hover:opacity-100 cursor-pointer"
                        style={{ color: mirrorPrimary ? theme.accent : theme.text }}
                        title="Espejo de vista"
                      >
                        <FlipHorizontal2 className="w-3.5 h-3.5" />
                      </button>
                      <button
                        onClick={() => setZoomPrimary((z) => Math.max(60, z - 10))}
                        className="cursor-pointer"
                      >
                        -
                      </button>
                      <span>{zoomPrimary}%</span>
                      <button
                        onClick={() => setZoomPrimary((z) => Math.min(140, z + 10))}
                        className="cursor-pointer"
                      >
                        +
                      </button>
                      <button
                        onClick={() => {
                          setZoomPrimary(100);
                          setMirrorPrimary(false);
                        }}
                        className="opacity-70 hover:opacity-100 cursor-pointer"
                        title="Centrar"
                      >
                        <RotateCcw className="w-3 h-3" />
                      </button>
                    </div>
                  </div>

                  {/* Cuerpo desplegable estilo Blender para Reglas */}
                  {rulerDockerOpen && (
                    <div
                      className="w-52 rounded-lg border shadow-2xl p-2.5 space-y-2"
                      style={{
                        backgroundColor: theme.panel,
                        borderColor: theme.border,
                      }}
                    >
                      <div className="flex items-center justify-between text-[11px] font-semibold">
                        <span>Reglas y Geometría</span>
                        <button
                          onClick={() => setRulerDockerOpen(false)}
                          className="opacity-65 hover:opacity-100 cursor-pointer"
                        >
                          <X className="w-3 h-3" />
                        </button>
                      </div>
                      <div className="grid grid-cols-2 gap-1">
                        {RULERS.map((r) => (
                          <button
                            key={r.id}
                            onClick={() => setRuler(r.id)}
                            className="px-2 py-1.5 rounded text-[11px] font-medium border text-left cursor-pointer"
                            style={{
                              backgroundColor:
                                ruler === r.id ? theme.accent : theme.surface,
                              borderColor:
                                ruler === r.id ? theme.accent : theme.border,
                              color: ruler === r.id ? '#FFFFFF' : theme.text,
                            }}
                          >
                            {r.label}
                          </button>
                        ))}
                      </div>
                    </div>
                  )}
                </div>
              )}
            </div>

            {/* Vista Dividida / Duplicada */}
            {splitProject && !zenMode && (
              <div
                className="w-[42%] border-l relative flex items-center justify-center p-4 overflow-hidden"
                style={{ borderColor: theme.border }}
              >
                <div
                  className="absolute top-3 left-3 right-3 flex items-center justify-between px-2.5 py-1 rounded-md border text-xs z-10"
                  style={{ backgroundColor: theme.panel, borderColor: theme.border }}
                >
                  <span className="truncate font-medium">
                    {splitProject.id === activeProject.id
                      ? `Vista duplicada · ${splitProject.name}`
                      : `Referencia · ${splitProject.name}`}
                  </span>
                  <div className="flex items-center gap-2 shrink-0">
                    <button
                      onClick={() => setMirrorSplit((m) => !m)}
                      className="cursor-pointer"
                      style={{ color: mirrorSplit ? theme.accent : theme.text }}
                      title="Espejo vista 2"
                    >
                      <FlipHorizontal2 className="w-3.5 h-3.5" />
                    </button>
                    <span className="font-mono-tabular text-[11px]">{zoomSplit}%</span>
                    <button
                      onClick={() => setSplitProjectId(null)}
                      className="opacity-70 hover:opacity-100 cursor-pointer"
                    >
                      <X className="w-3.5 h-3.5" />
                    </button>
                  </div>
                </div>

                <div
                  className="relative shadow-xl rounded-sm border transition-transform duration-150"
                  style={{
                    width: 'min(480px, 92%)',
                    aspectRatio: '720 / 480',
                    borderColor: theme.border,
                    backgroundColor: splitProject.showPaper
                      ? splitProject.paperColor
                      : 'transparent',
                    transform: `scale(${zoomSplit / 100}) scaleX(${
                      mirrorSplit ? -1 : 1
                    })`,
                  }}
                >
                  <canvas
                    ref={splitCanvasRef}
                    width={720}
                    height={480}
                    onPointerDown={(e) =>
                      handlePanePointerDown('split', splitProject, mirrorSplit, e)
                    }
                    onPointerMove={(e) =>
                      handlePanePointerMove('split', splitProject, mirrorSplit, e)
                    }
                    onPointerUp={handlePanePointerUp}
                    className="w-full h-full block cursor-crosshair touch-none"
                  />
                </div>
              </div>
            )}
          </div>

          {/* ÁRBOL COMPLETO (SOLO BAJO DEMANDA) */}
          {!zenMode && showLayerTreeDrawer && (
            <aside
              className="w-72 border-l p-3 flex flex-col gap-2.5 shrink-0"
              style={{ backgroundColor: theme.panel, borderColor: theme.border }}
            >
              <div className="flex items-center justify-between">
                <span className="text-xs font-semibold">
                  Árbol de hojas y grupos
                </span>
                <div className="flex items-center gap-1">
                  <button
                    onClick={() => addNewLayer('group')}
                    className="px-2 py-1 rounded text-[11px] border cursor-pointer"
                    style={{ backgroundColor: theme.surface, borderColor: theme.border }}
                  >
                    + Grupo
                  </button>
                  <button
                    onClick={() => setShowLayerTreeDrawer(false)}
                    className="p-1 opacity-70 hover:opacity-100 cursor-pointer"
                  >
                    <X className="w-3.5 h-3.5" />
                  </button>
                </div>
              </div>

              <div className="flex gap-1.5">
                <input
                  value={layerSearch}
                  onChange={(e) => setLayerSearch(e.target.value)}
                  placeholder="Buscar capa..."
                  className="flex-1 px-2.5 py-1 rounded-md text-xs border outline-none"
                  style={{
                    backgroundColor: theme.surface,
                    borderColor: theme.border,
                    color: theme.text,
                  }}
                />
                <button
                  onClick={() =>
                    setLayerFilter((f) =>
                      f === 'all' ? 'visible' : f === 'visible' ? 'locked' : 'all'
                    )
                  }
                  className="px-2 py-1 rounded-md text-[11px] border cursor-pointer"
                  style={{ backgroundColor: theme.surface, borderColor: theme.border }}
                >
                  {layerFilter === 'all'
                    ? 'Todas'
                    : layerFilter === 'visible'
                    ? 'Vis'
                    : 'Bloq'}
                </button>
              </div>

              <div className="flex-1 overflow-y-auto space-y-1.5">
                {visibleTreeLayers.map((l) => {
                  const isAct = l.id === activeProject.activeLayerId;
                  const depth = l.parentId ? 1 : 0;
                  return (
                    <div
                      key={l.id}
                      onClick={() =>
                        updateProject(activeProject.id, (p) => ({
                          ...p,
                          activeLayerId: l.id,
                          activeGroupId: l.kind === 'group' ? l.id : l.parentId,
                        }))
                      }
                      className="p-2 rounded-md border flex items-center gap-2 cursor-pointer"
                      style={{
                        marginLeft: depth * 14,
                        backgroundColor: isAct ? theme.accentSoft : theme.surface,
                        borderColor: isAct ? theme.accent : theme.border,
                      }}
                    >
                      {l.kind === 'group' && (
                        <button
                          onClick={(e) => {
                            e.stopPropagation();
                            updateLayer(l.id, { expanded: !l.expanded });
                          }}
                          className="opacity-80"
                        >
                          {l.expanded ? (
                            <ChevronDown className="w-3.5 h-3.5" />
                          ) : (
                            <ChevronRight className="w-3.5 h-3.5" />
                          )}
                        </button>
                      )}

                      <LayerThumbPreview
                        layer={l}
                        paperColor={activeProject.paperColor}
                      />

                      <div className="flex-1 min-w-0">
                        <div className="text-xs font-medium truncate">
                          {l.clipping ? '↳ ' : ''}
                          {l.name}
                        </div>
                        <div
                          className="text-[10px] font-mono-tabular"
                          style={{ color: theme.muted }}
                        >
                          {Math.round(l.opacity * 100)}% · {l.blendMode} · {l.hold}f
                        </div>
                      </div>

                      <div className="flex items-center gap-0.5">
                        <button
                          onClick={(e) => {
                            e.stopPropagation();
                            moveLayer(l.id, -1);
                          }}
                          className="px-1 text-[11px] opacity-70 hover:opacity-100"
                          title="Subir"
                        >
                          ↑
                        </button>
                        <button
                          onClick={(e) => {
                            e.stopPropagation();
                            moveLayer(l.id, 1);
                          }}
                          className="px-1 text-[11px] opacity-70 hover:opacity-100"
                          title="Bajar"
                        >
                          ↓
                        </button>
                        <button
                          onClick={(e) => {
                            e.stopPropagation();
                            updateLayer(l.id, { visible: !l.visible });
                          }}
                          className="p-1 opacity-75 hover:opacity-100"
                        >
                          {l.visible ? (
                            <Eye className="w-3.5 h-3.5" />
                          ) : (
                            <EyeOff className="w-3.5 h-3.5" />
                          )}
                        </button>
                      </div>
                    </div>
                  );
                })}
              </div>
            </aside>
          )}
        </div>
      </div>

      {/* Modal discreto */}
      {showNotesModal && (
        <div
          className="fixed inset-0 z-50 bg-black/60 flex items-center justify-center p-4"
          onClick={() => setShowNotesModal(false)}
        >
          <div
            className="w-full max-w-lg rounded-xl border p-6 space-y-4 shadow-2xl"
            style={{ backgroundColor: theme.panel, borderColor: theme.border }}
            onClick={(e) => e.stopPropagation()}
          >
            <div className="flex items-center justify-between">
              <h2 className="text-base font-semibold">
                Bloc de Capas Unificadas + Dockers Colapsables Blender
              </h2>
              <button
                onClick={() => setShowNotesModal(false)}
                className="opacity-70 hover:opacity-100 cursor-pointer"
              >
                <X className="w-4 h-4" />
              </button>
            </div>
            <p className="text-xs leading-relaxed" style={{ color: theme.muted }}>
              Prueba el proyecto <strong>Flipbook_Salto</strong> con el botón{' '}
              <strong>Flipbook → Play</strong> arriba a la derecha: las mismas pestañas
              de capa funcionan como hojas de bloc (con Cebolla y duración/Hold en cada
              pestaña). Todo el borde inferior queda libre y los paneles laterales y
              secciones internas se colapsan estilo Blender.
            </p>
            <div className="flex items-center justify-between pt-2">
              <a
                href="/prototypes.zip"
                download="prototypes.zip"
                className="inline-flex items-center gap-1.5 px-3 py-1.5 rounded-md text-xs border"
                style={{ backgroundColor: theme.surface, borderColor: theme.border }}
              >
                <Download className="w-3.5 h-3.5" />
                prototypes.zip (Fase 1)
              </a>
              <button
                onClick={() => setShowNotesModal(false)}
                className="px-4 py-1.5 rounded-md text-xs font-medium text-white cursor-pointer"
                style={{ backgroundColor: theme.accent }}
              >
                Volver a la maqueta
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
}
