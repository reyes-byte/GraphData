#pragma once


inline constexpr const char *kGraphTemplate = R"HTML(
<!DOCTYPE html>

<svg width="800" height="600"></svg>
<script>__D3_SOURCE__</script>
<script>
    const svg = d3.select("svg");
    const graph = __GRAPH_DATA__;

    const link = d3.select("svg").selectAll("line").data(graph.links).join("line").attr("stroke", "#999");

    const label = svg.append("g")
                .selectAll("text")
                .data(graph.nodes)
                .join("text")
                .text(d => d.title);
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
        circle.attr("cx", d => d.x);
        circle.attr("cy", d => d.y);
        label.attr("x", d => d.x + 10).attr("y", d => d.y);

    });

    
</script>


)HTML";
