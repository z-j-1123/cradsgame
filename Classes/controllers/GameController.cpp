#include "GameController.h"
#include <algorithm>
#include <cmath>
#include "views/CardView.h"
#include "views/StackView.h"
#include "cocos2d.h"
#include "models/CardModel.h"
#include "json/document.h"

USING_NS_CC;  // 使用cocos2d命名空间

GameController::GameController(GameView* view) : _gameView(view) {
    if (_gameView) {
        _gameView->setOnCardClickCallback([this](int cardId) {
            onCardClicked(cardId);
            });

        _gameView->setOnUndoClickCallback([this]() {
            onUndoClicked();
            });
    }
}

GameController::~GameController() {
}

void GameController::startGame() {
    _gameModel.clear();
    _undoManager.clear();

    // 核心改动：删除硬编码的两个初始化方法，替换为读取JSON配置
    loadCardDataFromJson();

    updateView();
}

void GameController::updateView() {
    if (!_gameView) return;  // 如果视图为空，直接返回

    // 获取主牌区视图和底牌堆视图
    auto playfieldView = _gameView->getPlayfieldView();
    auto stackView = _gameView->getStackView();

    // 步骤1：清空视图 - 移除所有现有卡牌视图
    // 先移除主牌区的所有卡牌
    for (auto* card : playfieldView->getCards()) {
        playfieldView->removeCard(card);
    }
    // 再移除底牌堆的所有卡牌
    for (auto* card : stackView->getCards()) {
        stackView->removeCard(card);
    }

    // 步骤2：创建主牌区卡牌视图 - 保留坐标赋值 ✔️ 正常
    for (const auto& cardModel : _gameModel.playfieldCards) {
        auto* cardView = CardView::create(cardModel.face, cardModel.suit, cardModel.isFaceUp);
        cardView->setCardId(cardModel.id);  // 设置卡牌ID
        cardView->setPosition(Vec2(cardModel.posX, cardModel.posY));  // 主牌区保留坐标赋值
        playfieldView->addCard(cardView);  // 添加到主牌区视图
    }

    // 步骤3：创建底牌堆卡牌视图 - 删掉坐标赋值 ✔️ 核心修复
    for (const auto& cardModel : _gameModel.stackCards) {
        auto* cardView = CardView::create(cardModel.face, cardModel.suit, cardModel.isFaceUp);
        cardView->setCardId(cardModel.id);  // 只设置卡牌ID，不设置坐标
        stackView->addCard(cardView);  // 添加后，StackView会自动调用layoutCards排版坐标
    }

    // 步骤4：更新回退按钮的显示状态
    _gameView->showUndoButton(_undoManager.canUndo());
}

void GameController::onCardClicked(int cardId) {
    if (!_gameView) {
        CCLOG("GameView为空");
        return;
    }

    CCLOG("========== 卡牌点击: cardId=%d ==========", cardId);

    auto playfieldView = _gameView->getPlayfieldView();
    auto stackView = _gameView->getStackView();

    if (!playfieldView || !stackView) {
        CCLOG("视图为空");
        return;
    }

    CardView* clickedCard = playfieldView->findCardById(cardId);
    if (clickedCard) {
        handlePlayfieldCardMatch(cardId);
    }
    else {
        clickedCard = stackView->findCardById(cardId);
        if (clickedCard) {
            handleStackCardReplace(cardId);
        }
        else {
            CCLOG("未找到卡牌: cardId=%d", cardId);
        }
    }
}

void GameController::handleStackCardReplace(int clickedCardId) {
    auto stackView = _gameView->getStackView();
    auto topCard = stackView->getTopCard();

    if (!topCard) {
        CCLOG("没有顶部底牌");
        return;
    }

    CCLOG("处理底牌点击: clickedCardId=%d, topCardId=%d", clickedCardId, topCard->getCardId());

    if (topCard->getCardId() == clickedCardId) {
        CCLOG("点击的是顶部底牌，不能换底牌");
        return;
    }

    CardModel topCardModel = _gameModel.getCardById(topCard->getCardId());
    if (checkTopCardCanMatch(topCardModel)) {
        return;
    }

    CCLOG("顶部底牌无法匹配，允许换底牌");

    CardView* clickedCard = stackView->findCardById(clickedCardId);
    if (!clickedCard) return;

    CardModel clickedCardModel = _gameModel.getCardById(clickedCardId);

    int clickedIndex = -1;
    for (size_t i = 0; i < _gameModel.stackCards.size(); i++) {
        if (_gameModel.stackCards[i].id == clickedCardId) {
            clickedIndex = (int)i;
            break;
        }
    }

    UndoRecord record = createStackReplaceRecord(clickedCardId, clickedCardModel, clickedIndex, topCard->getCardId());

    moveCardToStackTop(clickedCardId, clickedIndex);

    _undoManager.push(record);

    Vec2 topPos = Vec2(StackView::kStackWidth - 200, StackView::kStackHeight / 2);

    clickedCard->playMoveAnimation(topPos, [this, clickedCard, stackView, clickedCardId]() {
        stackView->layoutCards();
        _gameView->showUndoButton(true);

        auto newTopCard = stackView->getTopCard();
        if (newTopCard) {
            CCLOG("换底牌完成，新的顶部卡牌ID: %d, 点数: %d",
                newTopCard->getCardId(),
                _gameModel.getCardById(newTopCard->getCardId()).face);
        }
        });
}

void GameController::handlePlayfieldCardMatch(int playfieldCardId) {
    auto playfieldView = _gameView->getPlayfieldView();
    auto stackView = _gameView->getStackView();
    auto topCard = stackView->getTopCard();

    if (!topCard) return;

    CardModel playfieldCard = _gameModel.getCardById(playfieldCardId);
    CardModel stackCard = _gameModel.getCardById(topCard->getCardId());

    if (playfieldCard.id == -1 || stackCard.id == -1) return;

    if (!canMatch(playfieldCard.face, stackCard.face)) {
        CCLOG("卡牌不匹配: %d 和 %d", playfieldCard.face, stackCard.face);
        return;
    }

    UndoRecord record = createPlayfieldMatchRecord(playfieldCardId, playfieldCard, stackCard);

    CardView* cardView = playfieldView->findCardById(playfieldCardId);
    if (!cardView) return;

    Vec2 topPos = topCard->getPosition();

    _gameModel.removeCardFromPlayfield(playfieldCardId);

    int oldTopCardId = stackCard.id;

    _gameModel.removeCardFromStack(oldTopCardId);

    CardModel newTopCard = playfieldCard;
    newTopCard.posX = 800;
    newTopCard.posY = 290;
    _gameModel.addCardToStack(newTopCard);

    _undoManager.push(record);

    cardView->playMoveAnimation(topPos, [this, cardView, playfieldView, stackView, oldTopCardId]() {
        playfieldView->removeCard(cardView);

        CardView* oldTopCardView = stackView->findCardById(oldTopCardId);
        if (oldTopCardView) {
            stackView->removeCard(oldTopCardView);
        }

        stackView->addCard(cardView);
        stackView->layoutCards();

        _gameView->showUndoButton(true);
        });
}

void GameController::onUndoClicked() {
    if (!_undoManager.canUndo()) {
        return;
    }

    UndoRecord record = _undoManager.undo();

    if (record.moveType == MoveType::STACK_REPLACE) {
        undoStackReplace(record);
    }
    else if (record.moveType == MoveType::PLAYFIELD_MATCH) {
        undoPlayfieldMatch(record);
    }
}

bool GameController::canMatch(int card1Face, int card2Face) const {
    return std::abs(card1Face - card2Face) == 1;
}

void GameController::loadCardDataFromJson()
{
    // 1. 读取JSON文件内容
    std::string jsonPath = "res1/level_config.json";
    std::string jsonContent = FileUtils::getInstance()->getStringFromFile(jsonPath);
    if (jsonContent.empty())
    {
        CCLOG("读取JSON失败！路径错误: %s", jsonPath.c_str());
        return;
    }

    // 2. 解析JSON根节点
    rapidjson::Document doc;
    doc.Parse(jsonContent.c_str());
    if (doc.HasParseError())
    {
        CCLOG("JSON解析错误！错误码: %d", doc.GetParseError());
        return;
    }

    // 3. 解析主牌区 Playfield 卡牌
    if (doc.HasMember("Playfield") && doc["Playfield"].IsArray())
    {
        const rapidjson::Value& playfieldArray = doc["Playfield"];
        for (rapidjson::SizeType i = 0; i < playfieldArray.Size(); i++)
        {
            const rapidjson::Value& cardJson = playfieldArray[i];
            int face = cardJson["CardFace"].GetInt();
            int suit = cardJson["CardSuit"].GetInt();
            float x = cardJson["Position"]["x"].GetFloat();
            float y = cardJson["Position"]["y"].GetFloat();
            // 添加到主牌区模型
            _gameModel.addCardToPlayfield(createCard(face, suit, x, y));
        }
    }

    // 4. 解析底牌堆 Stack 卡牌
    if (doc.HasMember("Stack") && doc["Stack"].IsArray())
    {
        const rapidjson::Value& stackArray = doc["Stack"];
        for (rapidjson::SizeType i = 0; i < stackArray.Size(); i++)
        {
            const rapidjson::Value& cardJson = stackArray[i];
            int face = cardJson["CardFace"].GetInt();
            int suit = cardJson["CardSuit"].GetInt();
            float x = cardJson["Position"]["x"].GetFloat();
            float y = cardJson["Position"]["y"].GetFloat();
            // 添加到底牌堆模型
            _gameModel.addCardToStack(createCard(face, suit, x, y));
        }
    }
    CCLOG("JSON配置加载完成！主牌区卡牌数: %d, 底牌堆卡牌数: %d",
        (int)_gameModel.playfieldCards.size(), (int)_gameModel.stackCards.size());
}


CardModel GameController::createCard(int face, int suit, float posX, float posY) {
    CardModel card;
    card.id = _gameModel.getNextCardId();
    card.face = face;
    card.suit = suit;
    card.isFaceUp = true;
    card.posX = posX;
    card.posY = posY;
    return card;
}

bool GameController::checkTopCardCanMatch(const CardModel& topCardModel) const {
    auto playfieldView = _gameView->getPlayfieldView();
    if (!playfieldView) return false;

    for (auto* playfieldCard : playfieldView->getCards()) {
        CardModel playfieldCardModel = _gameModel.getCardById(playfieldCard->getCardId());
        if (canMatch(playfieldCardModel.face, topCardModel.face)) {
            return true;
        }
    }
    return false;
}

void GameController::moveCardToStackTop(int clickedCardId, int clickedIndex) {
    auto stackView = _gameView->getStackView();
    if (!stackView) return;

    if (clickedIndex >= 0 && clickedIndex < (int)_gameModel.stackCards.size() - 1) {
        CardModel temp = _gameModel.stackCards[clickedIndex];
        _gameModel.stackCards.erase(_gameModel.stackCards.begin() + clickedIndex);
        _gameModel.stackCards.push_back(temp);

        CardView* clickedCard = stackView->findCardById(clickedCardId);
        if (clickedCard) {
            auto& cards = stackView->getCards();
            auto it = std::find(cards.begin(), cards.end(), clickedCard);
            if (it != cards.end() && it != cards.end() - 1) {
                CardView* tempCard = *it;
                cards.erase(it);
                cards.push_back(tempCard);
            }
        }
    }
}

UndoRecord GameController::createStackReplaceRecord(int clickedCardId, const CardModel& clickedCardModel,
    int clickedIndex, int topCardId) {
    auto stackView = _gameView->getStackView();
    CardView* clickedCard = stackView ? stackView->findCardById(clickedCardId) : nullptr;

    UndoRecord record;
    record.cardId = clickedCardId;
    record.moveType = MoveType::STACK_REPLACE;
    record.originalPos = clickedCard ? clickedCard->getPosition() : Vec2::ZERO;
    record.originalParent = 1;
    record.targetCardId = topCardId;
    record.cardFace = clickedCardModel.face;
    record.cardSuit = clickedCardModel.suit;
    record.originalStackIndex = clickedIndex;
    return record;
}

UndoRecord GameController::createPlayfieldMatchRecord(int playfieldCardId, const CardModel& playfieldCard,
    const CardModel& stackCard) {
    UndoRecord record;
    record.cardId = playfieldCardId;
    record.moveType = MoveType::PLAYFIELD_MATCH;
    record.originalPos = Vec2(playfieldCard.posX, playfieldCard.posY);
    record.originalParent = 0;
    record.targetCardId = stackCard.id;
    record.cardFace = playfieldCard.face;
    record.cardSuit = playfieldCard.suit;
    record.oldTopCardFace = stackCard.face;
    record.oldTopCardSuit = stackCard.suit;
    return record;
}

void GameController::undoStackReplace(const UndoRecord& record) {
    auto stackView = _gameView->getStackView();
    if (!stackView) return;

    CardView* cardView = stackView->findCardById(record.cardId);
    if (!cardView) return;

    if (record.originalStackIndex >= 0) {
        int currentIndex = -1;
        for (size_t i = 0; i < _gameModel.stackCards.size(); i++) {
            if (_gameModel.stackCards[i].id == record.cardId) {
                currentIndex = (int)i;
                break;
            }
        }

        if (currentIndex >= 0 && record.originalStackIndex < (int)_gameModel.stackCards.size()) {
            CardModel temp = _gameModel.stackCards[currentIndex];
            _gameModel.stackCards.erase(_gameModel.stackCards.begin() + currentIndex);
            if (record.originalStackIndex <= (int)_gameModel.stackCards.size()) {
                _gameModel.stackCards.insert(_gameModel.stackCards.begin() + record.originalStackIndex, temp);
            }
            else {
                _gameModel.stackCards.push_back(temp);
            }
        }
    }

    Vec2 originalPos = record.originalPos;
    cardView->playMoveAnimation(originalPos, [this, cardView, stackView]() {
        stackView->layoutCards();
        _gameView->showUndoButton(_undoManager.canUndo());
        });
}

void GameController::undoPlayfieldMatch(const UndoRecord& record) {
    auto playfieldView = _gameView->getPlayfieldView();
    auto stackView = _gameView->getStackView();
    if (!playfieldView || !stackView) return;

    CardView* cardView = stackView->findCardById(record.cardId);
    if (!cardView) return;

    CardModel originalCard;
    originalCard.id = record.cardId;
    originalCard.face = record.cardFace;
    originalCard.suit = record.cardSuit;
    originalCard.posX = record.originalPos.x;
    originalCard.posY = record.originalPos.y;
    originalCard.isFaceUp = true;

    CardModel oldTopCard;
    oldTopCard.id = record.targetCardId;
    oldTopCard.face = record.oldTopCardFace;
    oldTopCard.suit = record.oldTopCardSuit;
    oldTopCard.posX = 800;
    oldTopCard.posY = 290;
    oldTopCard.isFaceUp = true;

    _gameModel.removeCardFromStack(record.cardId);

    _gameModel.addCardToStack(oldTopCard);

    _gameModel.addCardToPlayfield(originalCard);

    Vec2 originalPos = record.originalPos;
    cardView->playMoveAnimation(originalPos, [this, cardView, playfieldView, stackView, oldTopCard]() {
        stackView->removeCard(cardView);

        CardView* oldTopCardView = CardView::create(oldTopCard.face, oldTopCard.suit, oldTopCard.isFaceUp);
        if (oldTopCardView) {
            oldTopCardView->setCardId(oldTopCard.id);
            oldTopCardView->setPosition(Vec2(oldTopCard.posX, oldTopCard.posY));
            stackView->addCard(oldTopCardView);
        }

        playfieldView->addCard(cardView);

        stackView->layoutCards();
        _gameView->showUndoButton(_undoManager.canUndo());
        });
}