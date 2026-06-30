#pragma once


inline constexpr const char *kGraphTemplate = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>GraphData</title>
<style>
    :root {
        --bg:    #1a1a1a;
        --node:  #8b7fd4;
        --link:  #4a4a4a;
        --label: #c2c2c2;
    }
    html, body { margin: 0; height: 100%; background: var(--bg); overflow: hidden; }
    svg { display: block; width: 100vw; height: 100vh; cursor: grab; }
    svg:active { cursor: grabbing; }
    line   { stroke: var(--link); stroke-opacity: 0.6; }
    circle { fill: var(--node); stroke: var(--bg); stroke-width: 1.5px; cursor: pointer; }
    text   { fill: var(--label); font: 11px system-ui, sans-serif; text-anchor: middle;
             user-select: none; pointer-events: none; }
</style>
</head>
<body>
<svg></svg>
<script>__D3_SOURCE__</script>
<script>
"use strict";

const graph = __GRAPH_DATA__;

let width  = window.innerWidth;
let height = window.innerHeight;

const svg = d3.select("svg").attr("width", width).attr("height", height);

// Precompute degree (link count) + adjacency while source/target are still
// plain ids -- forceLink() rewrites them into node object references below.
const degree = {};
const neighbours = new Map();
for (const n of graph.nodes) { degree[n.id] = 0; neighbours.set(n.id, new Set([n.id])); }
for (const l of graph.links) {
    degree[l.source]++; degree[l.target]++;
    neighbours.get(l.source).add(l.target);
    neighbours.get(l.target).add(l.source);
}
// Radius grows with degree, sqrt so hubs don't balloon.
const radius = d => 5 + 2.2 * Math.sqrt(degree[d.id] || 0);

// One <g> that the zoom transform rides on -- pan/zoom the whole scene at once.
const scene = svg.append("g");

// The force layout: link springs, node repulsion, gravity to centre, no overlap.
const simulation = d3.forceSimulation(graph.nodes)
    .force("link",    d3.forceLink(graph.links).id(d => d.id).distance(70).strength(0.6))
    .force("charge",  d3.forceManyBody().strength(-180))
    .force("center",  d3.forceCenter(width / 2, height / 2))
    .force("collide", d3.forceCollide().radius(d => radius(d) + 6));

const link = scene.append("g")
    .selectAll("line")
    .data(graph.links)
    .join("line")
        .attr("stroke-width", d => Math.sqrt(d.weight || 1));

const node = scene.append("g")
    .selectAll("circle")
    .data(graph.nodes)
    .join("circle")
        .attr("r", radius)
    .call(drag(simulation));

const label = scene.append("g")
    .selectAll("text")
    .data(graph.nodes)
    .join("text")
        .text(d => d.title)
        .attr("dy", d => radius(d) + 13);

// Pan + zoom on the svg; node drag (below) stops propagation so it won't pan.
svg.call(d3.zoom()
    .scaleExtent([0.15, 8])
    .on("zoom", (event) => {
        scene.attr("transform", event.transform);
        label.style("display", event.transform.k < 0.5 ? "none" : null); // hide when far out
    }));

// Hover spotlight: highlight a node + its neighbours, fade everything else.
node.on("mouseover", (event, d) => {
        const adj = neighbours.get(d.id);
        node.style("opacity",  o => adj.has(o.id) ? 1 : 0.12);
        label.style("opacity", o => adj.has(o.id) ? 1 : 0.08);
        link.style("stroke-opacity",
                   l => (l.source.id === d.id || l.target.id === d.id) ? 0.95 : 0.04);
    })
    .on("mouseout", () => {                 // null -> fall back to the stylesheet
        node.style("opacity", null);
        label.style("opacity", null);
        link.style("stroke-opacity", null);
    });

// Each tick: copy the simulation's computed x/y onto the SVG elements.
simulation.on("tick", () => {
    link.attr("x1", d => d.source.x).attr("y1", d => d.source.y)
        .attr("x2", d => d.target.x).attr("y2", d => d.target.y);
    node.attr("cx", d => d.x).attr("cy", d => d.y);
    label.attr("x", d => d.x).attr("y", d => d.y);
});

// Drag: pin the node under the cursor, release it on drop.
function drag(sim) {
    return d3.drag()
        .on("start", (event, d) => {
            if (!event.active) sim.alphaTarget(0.3).restart();
            d.fx = d.x; d.fy = d.y;
        })
        .on("drag",  (event, d) => { d.fx = event.x; d.fy = event.y; })
        .on("end",   (event, d) => {
            if (!event.active) sim.alphaTarget(0);
            d.fx = null; d.fy = null;
        });
}

// Keep the canvas filling the window.
window.addEventListener("resize", () => {
    width = window.innerWidth; height = window.innerHeight;
    svg.attr("width", width).attr("height", height);
    simulation.force("center", d3.forceCenter(width / 2, height / 2));
    simulation.alpha(0.3).restart();
});
</script>
</body>
</html>
)HTML";
