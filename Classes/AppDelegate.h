
#ifndef  _APP_DELEGATE_H_
#define  _APP_DELEGATE_H_

#include "cocos2d.h"

/**
 * 
 * 整个游戏的入口类
 */
class  AppDelegate : private cocos2d::Application
{
public:
    AppDelegate();

    virtual ~AppDelegate();


    virtual void initGLContextAttrs();

    /**
     * @brief 应用程序启动完成时调用
     */
    virtual bool applicationDidFinishLaunching();

    /**
     * @brief 应用程序进入后台时调用
     */
    virtual void applicationDidEnterBackground();

    /**
     * @brief 应用程序重新进入前台时调用
     */
    virtual void applicationWillEnterForeground();
};

#endif // _APP_DELEGATE_H_

