#pragma once
#include "SlideDeck.hpp"
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bos::slides {

struct DiagramNode {
    std::string id;
    std::string label;
    uint32_t layer{0};
    Vec2 position{0.0f, 0.0f};
    Vec2 size{150.0f, 52.0f};
};

struct DiagramEdge {
    std::string from_id;
    std::string to_id;
    Vec2 start_pt{0.0f, 0.0f};
    Vec2 end_pt{0.0f, 0.0f};
};

struct VectorDiagramScene {
    bool left_to_right{false};
    std::vector<DiagramNode> nodes;
    std::vector<DiagramEdge> edges;
};

class MermaidLayoutEngine {
public:
    [[nodiscard]] static VectorDiagramScene layout_flowchart(std::string_view mermaid_src,
                                                             Vec2 origin = {40.0f, 40.0f}) {
        VectorDiagramScene scene{};
        std::unordered_map<std::string, size_t> node_lookup;

        auto ensure_node = [&](std::string_view raw_token) -> std::string {
            raw_token = trim(raw_token);
            std::string id(raw_token);
            std::string label(raw_token);

            const size_t open_b = raw_token.find('[');
            const size_t close_b = raw_token.rfind(']');
            if (open_b != std::string_view::npos && close_b != std::string_view::npos && close_b > open_b) {
                id = std::string(trim(raw_token.substr(0, open_b)));
                label = std::string(trim(raw_token.substr(open_b + 1, close_b - open_b - 1)));
            }
            if (id.empty()) return {};

            auto it = node_lookup.find(id);
            if (it == node_lookup.end()) {
                const size_t idx = scene.nodes.size();
                node_lookup[id] = idx;
                scene.nodes.push_back(DiagramNode{id, label, 0, origin, {150.0f, 52.0f}});
            } else if (label != id) {
                scene.nodes[it->second].label = label;
            }
            return id;
        };

        // Split by ';' or '\n'
        size_t pos = 0;
        while (pos < mermaid_src.size()) {
            size_t next = mermaid_src.find_first_of(";\n", pos);
            std::string_view stmt = (next == std::string_view::npos)
                ? mermaid_src.substr(pos)
                : mermaid_src.substr(pos, next - pos);
            stmt = trim(stmt);

            if (stmt.starts_with("graph ")) {
                if (stmt.find("LR") != std::string_view::npos) scene.left_to_right = true;
            } else {
                const size_t arrow = stmt.find("-->");
                if (arrow != std::string_view::npos) {
                    std::string src_id = ensure_node(stmt.substr(0, arrow));
                    std::string dst_id = ensure_node(stmt.substr(arrow + 3));
                    if (!src_id.empty() && !dst_id.empty()) {
                        scene.edges.push_back(DiagramEdge{src_id, dst_id, {}, {}});
                        const size_t s_idx = node_lookup[src_id];
                        const size_t d_idx = node_lookup[dst_id];
                        scene.nodes[d_idx].layer = std::max(scene.nodes[d_idx].layer, scene.nodes[s_idx].layer + 1);
                    }
                }
            }

            if (next == std::string_view::npos) break;
            pos = next + 1;
        }

        // Assign Vec2 coordinates by DAG layer
        std::unordered_map<uint32_t, uint32_t> layer_counts;
        for (auto& node : scene.nodes) {
            const uint32_t slot = layer_counts[node.layer]++;
            if (scene.left_to_right) {
                node.position.x = origin.x + static_cast<float>(node.layer) * 210.0f;
                node.position.y = origin.y + static_cast<float>(slot) * 90.0f;
            } else {
                node.position.x = origin.x + static_cast<float>(slot) * 190.0f;
                node.position.y = origin.y + static_cast<float>(node.layer) * 105.0f;
            }
        }

        // Compute edge start/end attachment points
        for (auto& edge : scene.edges) {
            const auto& src = scene.nodes[node_lookup[edge.from_id]];
            const auto& dst = scene.nodes[node_lookup[edge.to_id]];
            if (scene.left_to_right) {
                edge.start_pt = {src.position.x + src.size.x, src.position.y + src.size.y * 0.5f};
                edge.end_pt   = {dst.position.x,              dst.position.y + dst.size.y * 0.5f};
            } else {
                edge.start_pt = {src.position.x + src.size.x * 0.5f, src.position.y + src.size.y};
                edge.end_pt   = {dst.position.x + dst.size.x * 0.5f, dst.position.y};
            }
        }

        return scene;
    }

private:
    static std::string_view trim(std::string_view sv) {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    }
};

} // namespace bos::slides
