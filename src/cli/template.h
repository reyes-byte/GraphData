#pragma once


inline constexpr const char *kGraphTemplate = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>GraphData</title>
<style>
    html, body { margin: 0; height: 100%; background: #1a1a1a; overflow: hidden; }
    canvas { display: block; cursor: grab; }
    canvas:active { cursor: grabbing; }
</style>
</head>
<body>
<canvas id="graph"></canvas>
<script>__D3_SOURCE__</script>
<script>
"use strict";

const graph = __GRAPH_DATA__;

const COL_BG    = "#1a1a1a";
const COL_NODE  = "#8b7fd4";
const COL_LINK  = "#4a4a4a";
const COL_HOT   = "#cfc4ff";   // hovered node + its edges/neighbours
const COL_LABEL = "#c2c2c2";

// ---- canvas + hi-dpi sizing --------------------------------------------
// SVG made one DOM node per circle/line (~9k) and the force tick mutated every
// one of them each frame -> the browser re-lays-out constantly. Canvas is a
// single bitmap: we just clear and repaint, so 2k+ nodes stay smooth.
const canvas = document.getElementById("graph");
const ctx    = canvas.getContext("2d");
let width, height, dpr;

function resize() {
    width  = window.innerWidth;
    height = window.innerHeight;
    dpr    = window.devicePixelRatio || 1;
    canvas.width  = Math.floor(width  * dpr);   // backing store in device px
    canvas.height = Math.floor(height * dpr);
    canvas.style.width  = width  + "px";        // CSS size in layout px
    canvas.style.height = height + "px";
}
resize();

// ---- degree + adjacency (while source/target are still plain ids) -------
const degree = {};
const neighbours = new Map();
for (const n of graph.nodes) { degree[n.id] = 0; neighbours.set(n.id, new Set([n.id])); }
for (const l of graph.links) {
    degree[l.source]++; degree[l.target]++;
    neighbours.get(l.source).add(l.target);
    neighbours.get(l.target).add(l.source);
}
const radius = d => 5 + 2.2 * Math.sqrt(degree[d.id] || 0);

// ---- force layout (unchanged: forceLink rewrites source/target to objects) --
const simulation = d3.forceSimulation(graph.nodes)
    .force("link",    d3.forceLink(graph.links).id(d => d.id).distance(70).strength(0.6))
    .force("charge",  d3.forceManyBody().strength(-180))
    .force("center",  d3.forceCenter(width / 2, height / 2))
    .force("collide", d3.forceCollide().radius(d => radius(d) + 6))
    .on("tick", draw);

let transform = d3.zoomIdentity;   // current pan/zoom
let hovered   = null;              // node under the cursor, or null

// ---- interaction --------------------------------------------------------
// helper: pointer (canvas CSS px) -> graph coords
function toGraph(clientX, clientY) {
    const r = canvas.getBoundingClientRect();
    return transform.invert([clientX - r.left, clientY - r.top]);
}

d3.select(canvas)
  // drag a node: only fires when the gesture actually grabs one (subject != null)
  .call(d3.drag()
      .subject((event) => {
          const [gx, gy] = transform.invert([event.x, event.y]);
          return simulation.find(gx, gy, 40 / transform.k);   // null if empty space
      })
      .on("start", (event) => {
          if (!event.subject) return;
          if (!event.active) simulation.alphaTarget(0.3).restart();
          event.subject.fx = event.subject.x;
          event.subject.fy = event.subject.y;
      })
      .on("drag", (event) => {
          if (!event.subject) return;
          const [gx, gy] = transform.invert([event.x, event.y]);
          event.subject.fx = gx; event.subject.fy = gy;
      })
      .on("end", (event) => {
          if (!event.subject) return;
          if (!event.active) simulation.alphaTarget(0);
          event.subject.fx = null; event.subject.fy = null;
      }))
  // pan/zoom: reject a mousedown that lands on a node so drag wins instead
  .call(d3.zoom()
      .scaleExtent([0.05, 8])
      .filter((event) => {
          if (event.type === "mousedown") {
              const [gx, gy] = toGraph(event.clientX, event.clientY);
              return !simulation.find(gx, gy, 30 / transform.k);
          }
          return true;   // wheel / dblclick always allowed
      })
      .on("zoom", (event) => { transform = event.transform; draw(); }));

canvas.addEventListener("mousemove", (event) => {
    const [gx, gy] = toGraph(event.clientX, event.clientY);
    const found = simulation.find(gx, gy, 30 / transform.k) || null;
    if (found !== hovered) { hovered = found; draw(); }   // redraw only on change
});

window.addEventListener("resize", () => {
    resize();
    simulation.force("center", d3.forceCenter(width / 2, height / 2));
    simulation.alpha(0.3).restart();
});

// ---- render -------------------------------------------------------------
function draw() {
    // clear in device space, then set up dpr + pan/zoom so we draw in graph coords
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, canvas.width, canvas.height);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.translate(transform.x, transform.y);
    ctx.scale(transform.k, transform.k);

    const adj = hovered ? neighbours.get(hovered.id) : null;

    // links: dim layer (one batched path), then hot layer if hovering
    ctx.lineWidth   = 1 / transform.k;          // ~1px on screen at any zoom
    ctx.strokeStyle = COL_LINK;
    ctx.globalAlpha = hovered ? 0.05 : 0.5;
    ctx.beginPath();
    for (const l of graph.links) {
        if (hovered && (l.source.id === hovered.id || l.target.id === hovered.id)) continue;
        ctx.moveTo(l.source.x, l.source.y);
        ctx.lineTo(l.target.x, l.target.y);
    }
    ctx.stroke();

    if (hovered) {
        ctx.lineWidth   = 1.6 / transform.k;
        ctx.strokeStyle = COL_HOT;
        ctx.globalAlpha = 0.9;
        ctx.beginPath();
        for (const l of graph.links) {
            if (l.source.id === hovered.id || l.target.id === hovered.id) {
                ctx.moveTo(l.source.x, l.source.y);
                ctx.lineTo(l.target.x, l.target.y);
            }
        }
        ctx.stroke();
    }

    // nodes (one arc fill each -- cheap on canvas)
    for (const n of graph.nodes) {
        const focus = !hovered || adj.has(n.id);
        ctx.globalAlpha = focus ? 1 : 0.12;
        ctx.fillStyle   = (hovered && n.id === hovered.id) ? COL_HOT : COL_NODE;
        ctx.beginPath();
        ctx.arc(n.x, n.y, radius(n), 0, 2 * Math.PI);
        ctx.fill();
    }

    // labels: only when zoomed in, only on-screen nodes (keeps fillText bounded)
    if (transform.k >= 0.6) {
        ctx.globalAlpha = 1;
        ctx.fillStyle   = COL_LABEL;
        ctx.font        = "11px system-ui, sans-serif";
        ctx.textAlign   = "center";
        ctx.textBaseline = "top";
        for (const n of graph.nodes) {
            if (hovered && !adj.has(n.id)) continue;
            const sx = transform.applyX(n.x), sy = transform.applyY(n.y);
            if (sx < -40 || sx > width + 40 || sy < -20 || sy > height + 20) continue;
            ctx.fillText(n.title || "", n.x, n.y + radius(n) + 2);
        }
    }

    ctx.globalAlpha = 1;
}

draw();
</script>
</body>
</html>
)HTML";
