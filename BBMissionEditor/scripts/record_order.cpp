#include "editor.h"
#include <algorithm>

namespace bb
{
bool Editor::moveRecord(int chain, int block, int kind, int from, int to)
{
    if (closing || documents.empty() || chain < 0 || chain >= ChainCount || block < 0 ||
        block >= BlockCount || (kind != 0 && kind != 1))
        return false;
    const auto &source = mission().chains[chain].blocks[block];
    const int count = int(kind ? source.events.size() : source.commands.size());
    if (from < 0 || from >= count || to < 0 || to >= count || from == to || !commitInputs())
        return false;
    auto reordered = mission().chains[chain].blocks[block];
    auto move = [from, to](auto &records)
    {
        if (from < to)
            std::rotate(records.begin() + from, records.begin() + from + 1,
                        records.begin() + to + 1);
        else
            std::rotate(records.begin() + to, records.begin() + from, records.begin() + from + 1);
    };
    if (kind)
        move(reordered.events);
    else
        move(reordered.commands);
    if (blockSemantic(reordered) == blockSemantic(mission().chains[chain].blocks[block]))
        return false; // Indistinguishable rows have no ordering edit to record.
    view->cancelConnection();
    edit(kind ? "Move condition" : "Move command",
         [&]
         {
             mission().chains[chain].blocks[block] = std::move(reordered);
             if (auto node = nodes[chain * BlockCount + block]; node && node->kind == kind)
             {
                 if (node->index == from)
                     node->index = to;
                 else if (from < to && node->index > from && node->index <= to)
                     --node->index;
                 else if (to < from && node->index >= to && node->index < from)
                     ++node->index;
             }
         });
    // Event destinations move with their records, so their Edge targets must
    // be recreated even though the number of rows has not changed.
    relink();
    if (auto node = nodes[chain * BlockCount + block]; node && node->kind >= 0)
        queueForm(node);
    return true;
}

void Editor::recordMenu(int chain, int block, int kind, int index, QPoint point)
{
    if (closing || documents.empty() || chain < 0 || chain >= ChainCount || block < 0 ||
        block >= BlockCount || (kind != 0 && kind != 1) || !commitInputs())
        return;
    const auto &data = mission().chains[chain].blocks[block];
    const int count = int(kind ? data.events.size() : data.commands.size());
    if (index < 0 || index >= count)
        return;
    const auto before = blockSemantic(data);
    const int generation = layoutGeneration, documentId = documentIndex, mode = chainIndex;
    QMenu menu(this);
    auto earlier = menu.addAction(
        QIcon::fromTheme("go-up", style()->standardIcon(QStyle::SP_ArrowUp)), "Move earlier");
    earlier->setObjectName("moveScriptRecordEarlier");
    earlier->setEnabled(index > 0);
    auto later = menu.addAction(
        QIcon::fromTheme("go-down", style()->standardIcon(QStyle::SP_ArrowDown)), "Move later");
    later->setObjectName("moveScriptRecordLater");
    later->setEnabled(index + 1 < count);
    if (!kind)
    {
        const auto hint =
            "Delays stay unchanged. The game sorts commands by delay; row order breaks ties.";
        earlier->setToolTip(hint);
        later->setToolTip(hint);
        menu.setToolTipsVisible(true);
    }
    auto action = menu.exec(point);
    if (!action || closing || generation != layoutGeneration || documentId != documentIndex ||
        mode != chainIndex || before != blockSemantic(mission().chains[chain].blocks[block]))
        return;
    moveRecord(chain, block, kind, index, index + (action == earlier ? -1 : 1));
}
} // namespace bb
