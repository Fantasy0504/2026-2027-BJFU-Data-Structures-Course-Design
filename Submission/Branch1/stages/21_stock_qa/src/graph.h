#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace stockqa {

using VertexId = std::size_t;
using EvidenceId = std::size_t;

enum class EntityType : std::size_t {
    Stock, Institution, Exchange, IndustryCode, IndustryMajor, IndustryMinor,
    Province, City, Address, Business,
};

enum class Relation : std::size_t {
    Institution, Exchange, IndustryCode, IndustryMajor, IndustryMinor,
    Province, City, Address, Business,
};

inline constexpr std::array<std::string_view, 10> EntityNames{
    "股票简称", "机构", "上市交易所", "行业编码", "行业大类",
    "行业二级类", "省份", "城市", "地址", "主营业务",
};

struct RelationInfo {
    std::string_view name;
    EntityType tailType;
    std::string_view property;
    bool canRecommend;
};

inline constexpr std::array<RelationInfo, 9> Relations{{
    {"所属机构", EntityType::Institution, "所属机构", false},
    {"上市于", EntityType::Exchange, "上市交易所", true},
    {"具有行业编码", EntityType::IndustryCode, "行业编码", true},
    {"属于行业大类", EntityType::IndustryMajor, "行业大类", true},
    {"属于行业二级类", EntityType::IndustryMinor, "行业二级类", true},
    {"位于省份", EntityType::Province, "省份", true},
    {"位于城市", EntityType::City, "城市", true},
    {"具有注册地址", EntityType::Address, "注册地址", false},
    {"主营业务为", EntityType::Business, "主营业务", false},
}};

inline const RelationInfo& describe(Relation relation) {
    return Relations.at(static_cast<std::size_t>(relation));
}

inline std::string_view nameOf(EntityType type) {
    return EntityNames.at(static_cast<std::size_t>(type));
}

std::optional<Relation> relationNamed(std::string_view name);
std::string_view trim(std::string_view text);

struct ArcNode {
    VertexId adjvex;
    Relation relationship;
    EvidenceId evidence;
    const ArcNode* nextarc;
};

struct VNode {
    EntityType entity;
    std::string info;
    const ArcNode* firstarc = nullptr;
};

struct Triple {
    VertexId head;
    Relation relationship;
    VertexId tail;
};

class ALGraph {
public:
    ALGraph(std::istream& entities, std::istream& triples);
    static ALGraph load(const std::filesystem::path& directory);

    ALGraph(const ALGraph&) = delete;
    ALGraph& operator=(const ALGraph&) = delete;

    std::size_t vertexCount() const { return vertices_.size(); }
    std::size_t arcCount() const { return arcs_.size(); }
    std::size_t tripleCount() const { return arcCount() / 2; }
    std::size_t entityTypeCount() const;
    std::size_t relationTypeCount() const;
    const std::vector<VertexId>& stocks() const { return stocks_; }
    const VNode& vertex(VertexId id) const { return vertices_.at(id); }
    Triple evidence(EvidenceId id) const;

    std::optional<VertexId> resolve(std::string_view name, EntityType type) const;
    bool mentioned(VertexId id, std::string_view question) const;

private:
    std::optional<VertexId> findExact(std::string_view name, EntityType type) const;
    Triple resolveTriple(std::string_view row, std::size_t number) const;
    void addArc(VertexId first, VertexId second, Relation relation, EvidenceId evidence);

    std::vector<VNode> vertices_;
    // deque 保证尾部插入时，已挂入邻接表的弧指针仍然有效。
    std::deque<ArcNode> arcs_;
    std::array<std::unordered_map<std::string, VertexId>, EntityNames.size()> index_;
    std::array<std::unordered_map<std::string, std::optional<VertexId>>, EntityNames.size()> aliases_;
    std::vector<VertexId> stocks_;
    std::array<bool, Relations.size()> usedRelations_{};
};

}  // namespace stockqa
