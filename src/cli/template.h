#pragma once


inline constexpr const char *kGraphTemplate = R"HTML(
<!DOCTYPE html>

<svg width="800" height="600"></svg>
<script src="https://d3js.org/d3.v7.min.js"></script>
<script>
    const graph = __GRAPH_DATA__;

    const link = d3.select("svg").selectAll("line").data(graph.links).join("line").attr("stroke", "#999");

    const circle = d3.select("svg").selectAll("circle").data(graph.nodes).join("circle").attr("r", 8);
    const simulation = d3.forceSimulation(graph.nodes)
        .force("charge", d3.forceManyBody())
        .force("link", d3.forceLink(graph.links).id((d) => d.id))
        .force("center", d3.forceCenter(400,300));
    simulation.on("tick", () => {
        link.attr("x1", d => d.source.x)
                .attr("y1", d => d.source.y)
                .attr("x2", d => d.target.x)
                .attr("y2", d => d.target.y);
        circle.attr("cx", d => d.x)
        circle.attr("cy", d => d.y)
    });

    
</script>


)HTML";
