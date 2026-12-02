#ifndef OPENMW_MWRENDER_PINGPONGCULL_H
#define OPENMW_MWRENDER_PINGPONGCULL_H

#include <array>

#include <components/sceneutil/nodecallback.hpp>

#include "postprocessor.hpp"

namespace osg
{
    class StateSet;
    class Viewport;
}

namespace MWRender
{
    class PostProcessor;
    class PingPongCull : public SceneUtil::NodeCallback<PingPongCull, osg::Node*, osgUtil::CullVisitor*>
    {
    public:
        PingPongCull(PostProcessor* pp);
        ~PingPongCull();

        void operator()(osg::Node* node, osgUtil::CullVisitor* nv);

    private:
        void updateCameraHistory(osgUtil::CullVisitor* cv, unsigned int frameId);

        std::array<osg::Matrixf, 2> mLastViewMatrix;
        // Double precision so that the world translations (about 1e5 units) cancel in the reprojection
        osg::Matrixd mHistoryViewMatrix;
        osg::Matrixd mHistoryProjectionMatrix;
        unsigned int mHistoryFrame = 0;
        bool mHasHistory = false;
        osg::ref_ptr<osg::StateSet> mViewportStateset;
        osg::ref_ptr<osg::Viewport> mViewport;
        PostProcessor* mPostProcessor;
    };
}

#endif
