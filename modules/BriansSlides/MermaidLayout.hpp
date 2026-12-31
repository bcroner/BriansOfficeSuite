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
    std::string label{};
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

            // A[text], A(text), A((text)), A{text}, each optionally with "quoted" text
            const size_t open_b = raw_token.find_first_of("[({");
            if (open_b != std::string_view::npos) {
                id = std::string(trim(raw_token.substr(0, open_b)));
                std::string_view inner = raw_token.substr(open_b);
                while (!inner.empty() && std::string_view("[({\"/").find(inner.front()) != std::string_view::npos) inner.remove_prefix(1);
                while (!inner.empty() && std::string_view("])}\"/").find(inner.back()) != std::string_view::npos) inner.remove_suffix(1);
                label = std::string(trim(inner));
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

            if (stmt.starts_with("graph") || stmt.starts_with("flowchart")) {
                scene.left_to_right = stmt.find("LR") != std::string_view::npos || stmt.find("RL") != std::string_view::npos;
            } else {
                // A --> B -->|label| C is a chain of edges
                std::string prev;
                std::string label;
                std::string_view rest = stmt;
                while (!rest.empty()) {
                    size_t arrow = std::string_view::npos;
                    size_t arrow_len = 3;
                    for (const std::string_view kind : {"-->", "---", "==>", "-.->"}) {
                        const size_t at = rest.find(kind);
                        if (at < arrow) { arrow = at; arrow_len = kind.size(); }
                    }
                    if (prev.empty() && arrow == std::string_view::npos && rest.find_first_of("[({") == std::string_view::npos) break; // Not a node
                    const std::string id = ensure_node(rest.substr(0, arrow));
                    if (!prev.empty() && !id.empty()) scene.edges.push_back(DiagramEdge{prev, id, label, {}, {}});
                    prev = id;
                    label.clear();
                    if (arrow == std::string_view::npos) break;
                    rest = trim(rest.substr(arrow + arrow_len));
                    if (rest.starts_with('|')) {
                        const size_t end = rest.find('|', 1);
                        if (end == std::string_view::npos) break;
                        label = std::string(trim(rest.substr(1, end - 1)));
                        rest = trim(rest.substr(end + 1));
                    }
                }
            }

            if (next == std::string_view::npos) break;
            pos = next + 1;
        }

        // Edges that lead back to a node still being visited close a loop: they do not count for the layers
        std::vector<std::vector<size_t>> out_edges(scene.nodes.size());
        for (size_t i = 0; i < scene.edges.size(); ++i) out_edges[node_lookup[scene.edges[i].from_id]].push_back(i);
        std::vector<uint8_t> state(scene.nodes.size(), 0); // 1 = being visited, 2 = finished
        std::vector<bool> back(scene.edges.size(), false);
        for (size_t root = 0; root < scene.nodes.size(); ++root) {
            if (state[root] != 0) continue;
            std::vector<std::pair<size_t, size_t>> path{{root, 0}};
            state[root] = 1;
            while (!path.empty()) {
                const size_t n = path.back().first;
                if (path.back().second == out_edges[n].size()) { state[n] = 2; path.pop_back(); continue; }
                const size_t e = out_edges[n][path.back().second++];
                const size_t to = node_lookup[scene.edges[e].to_id];
                if (state[to] == 1) back[e] = true;
                else if (state[to] == 0) { state[to] = 1; path.emplace_back(to, 0); }
            }
        }

        // Longest path from a root
        for (size_t pass = 0; pass + 1 < scene.nodes.size(); ++pass) {
            bool moved = false;
            for (size_t i = 0; i < scene.edges.size(); ++i) {
                if (back[i]) continue;
                const auto& e = scene.edges[i];
                const auto& from = scene.nodes[node_lookup[e.from_id]];
                auto& to = scene.nodes[node_lookup[e.to_id]];
                if (to.layer < from.layer + 1) { to.layer = from.layer + 1; moved = true; }
            }
            if (!moved) break;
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
