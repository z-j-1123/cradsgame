#include "StackView.h"
#include "cocos2d.h"
#include <algorithm>

USING_NS_CC;  // 使用cocos2d命名空间

/**
 * 创建StackView对象（静态工厂方法）

 */
StackView* StackView::create() {
    StackView* ret = new (std::nothrow) StackView();
    if (ret && ret->init()) {
        ret->autorelease();
        return ret;
    }
    CC_SAFE_DELETE(ret);
    return nullptr;
}

/**
 * 初始化底牌堆视图
 * 
 * 设置底牌堆的大小（宽度和高度）
 */
bool StackView::init() {
    // 先初始化父类Node
    if (!Node::init()) return false;
    
    // 设置底牌堆的大小
    // kStackWidth = 1080（屏幕宽度）
    // kStackHeight = 580（底牌堆高度）
    this->setContentSize(Size(kStackWidth, kStackHeight));
    return true;
}

/**
 * 添加卡牌到底牌堆
 * 
 * 当需要显示一张新卡牌时，调用这个方法
 * 会将卡牌添加到底牌堆的卡牌列表中，并添加到场景中显示
 * 添加后会自动重新布局所有卡牌

 */
void StackView::addCard(CardView* cardView) {
    if (!cardView) return;  // 如果卡牌为空，直接返回
    
    // 将卡牌添加到卡牌列表（vector）
    // 注意：最后添加的卡牌会成为顶部卡牌（vector的最后一个元素）
    _cards.push_back(cardView);
    
    // 将卡牌添加到场景中，这样卡牌才能显示出来
    this->addChild(cardView);
    
    // 设置卡牌点击回调
    // 当玩家点击这张卡牌时，会调用_onCardClickCallback回调函数
    // 注意：这里使用统一的点击处理，实际点击事件在CardView中处理
    cardView->setOnClickCallback([this](int cardId) {
        if (_onCardClickCallback) {
            _onCardClickCallback(cardId);  // 调用回调，传入卡牌ID
        }
    });
    
    // 重新布局所有卡牌
    // 因为添加了新卡牌，需要重新计算每张卡牌的位置
    layoutCards();
}

/**
 * 从底牌堆移除卡牌
 * 
 * 当卡牌被移除或需要隐藏时，调用这个方法
 * 会从卡牌列表中移除，并从场景中删除
 */
void StackView::removeCard(CardView* cardView) {
    if (!cardView) return;  // 如果卡牌为空，直接返回
    
    // 在卡牌列表中找到这张卡牌
    auto it = std::find(_cards.begin(), _cards.end(), cardView);
    if (it != _cards.end()) {
        // 从列表中移除
        _cards.erase(it);
        // 从场景中移除（这样卡牌就不会显示了）
        this->removeChild(cardView);
    }
}

/**
 * 设置卡牌点击回调函数
 * 
 * 当玩家点击底牌堆的任何卡牌时，会调用这个回调函数
 */
void StackView::setOnCardClickCallback(const std::function<void(int)>& callback) {
    _onCardClickCallback = callback;
}

/**
 * 获取顶部卡牌（当前使用的底牌）
 * 
 * 顶部卡牌是底牌堆中最后一张卡牌（vector的最后一个元素）
 * 这是玩家当前可以使用的底牌，用于与主牌区的卡牌匹配
 */
CardView* StackView::getTopCard() const {
    if (_cards.empty()) return nullptr;  // 如果底牌堆为空，返回nullptr
    return _cards.back();  // 返回最后一张卡牌（顶部卡牌）
}

/**
 * 根据ID查找卡牌
 * 
 * 在底牌堆的所有卡牌中查找指定ID的卡牌
 * 
 * @param cardId 要查找的卡牌ID
 * @return 找到的卡牌视图，如果没找到返回nullptr
 */
CardView* StackView::findCardById(int cardId) const {
    // 遍历所有卡牌
    for (auto* card : _cards) {
        // 如果卡牌的ID匹配，返回这张卡牌
        if (card->getCardId() == cardId) {
            return card;
        }
    }
    return nullptr;  // 没找到，返回nullptr
}

/**
 * 布局底牌堆中的所有卡牌
 * 
 * 这个方法会计算每张卡牌的位置并设置：
 * - 主底牌（最后一张，顶部卡牌）：放在右边
 * - 备用底牌（前面的卡牌）：放在左边，垂直排列，不重叠以便点击
 * 
 * 布局规则：
 * 1. 最后一张卡牌是主底牌，放在右边固定位置
 * 2. 前面的卡牌是备用底牌，放在左边，垂直排列
 * 3. 卡牌之间不重叠，方便玩家点击
 */
void StackView::layoutCards() {
    if (_cards.empty()) return;  // 如果没有卡牌，直接返回
    
    float centerY = kStackHeight / 2;  // 手牌区垂直居中（Y轴不变，所有牌高度一致）
    float cardWidth = 120.0f;          // 卡牌宽度（和你原代码一致）
    float horizontalSpacing = 40.0f;   // ✅ 核心修改：水平间距（左右两张牌的距离），可按需调大/调小

    // 计算所有手牌的「总宽度」= 所有卡牌宽度总和 + 所有间距总和
    int cardCount = (int)_cards.size();
    float totalCardsWidth = cardCount * cardWidth + (cardCount - 1) * horizontalSpacing;
    
    // 计算「起始X坐标」：让整个手牌组在屏幕中水平居中，不会偏左/偏右
    float startX = (kStackWidth - totalCardsWidth) / 2.0f;
    Vec2 pos;
    // 遍历所有卡牌，设置【横向并排】的位置
    for (size_t i = 0; i < _cards.size(); i++) {
        if (i == _cards.size() - 1)
        {
            float offsetX = (cardWidth + horizontalSpacing) * (float)i+100; //顶牌的偏移
            pos = Vec2(startX + offsetX, centerY);
        }
        else {
            float offsetX = (cardWidth + horizontalSpacing) * (float)i; // 每张牌的X轴偏移
            pos = Vec2(startX + offsetX, centerY);                // Y轴永远是居中值，不变
        }
        // 设置卡牌位置
        _cards[i]->setPosition(pos);
        
        // 层级不变：索引越大，层级越高，顶牌显示在最前面
        _cards[i]->setLocalZOrder((int)i);
    }
}

/**
 * 获取顶部卡牌的位置
 * 
 * 返回顶部卡牌应该显示的位置（底牌区中心）
 */
cocos2d::Vec2 StackView::getTopCardPosition() const {
    // 顶部卡牌位置在底牌区中心
    return cocos2d::Vec2(kStackWidth / 2, kStackHeight / 2);
}

/**
 * 根据世界坐标查找被点击的卡牌
 * 
 * 当玩家点击屏幕时，传入世界坐标（屏幕坐标）
 * 这个方法会检查哪张卡牌被点击了
 * 从最上层（最后添加的卡牌）开始检查，这样点击重叠的卡牌时会选中最上层的
 */
CardView* StackView::findCardAtPosition(const cocos2d::Vec2& worldPos) const {
    // 从最上层（最后添加的卡牌）开始检查
    // rbegin()和rend()是反向迭代器，从后往前遍历
    for (auto it = _cards.rbegin(); it != _cards.rend(); ++it) {
        CardView* card = *it;
        // 如果卡牌不存在或不可见，跳过
        if (!card || !card->isVisible()) continue;
        
        // 将世界坐标转换为卡牌的本地坐标
        // 因为卡牌的位置是相对于父节点的，需要转换坐标系统
        Vec2 locationInCard = card->convertToNodeSpace(worldPos);
        
        // 获取卡牌的实际大小（考虑缩放）
        // 注意：这里简化处理，假设卡牌大小固定
        // 实际应该从CardView获取真实大小
        float cardWidth = 120.0f;  // 卡牌宽度（缩放后）
        float cardHeight = 170.0f;  // 卡牌高度（缩放后）
        // 创建卡牌的矩形区域（以卡牌中心为原点）
        Rect cardRect(-cardWidth / 2, -cardHeight / 2, cardWidth, cardHeight);
        
        // 检查点击位置是否在卡牌矩形内
        if (cardRect.containsPoint(locationInCard)) {
            return card;  // 找到了，返回这张卡牌
        }
    }
    return nullptr;  // 没找到，返回nullptr
}

