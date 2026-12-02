#include "pingpongcull.hpp"

#include <osg/Camera>
#include <osg/FrameBufferObject>
#include <osg/Texture2DArray>
#include <osg/Texture>
#include <osgUtil/CullVisitor>

#include <components/debug/debuglog.hpp>
#include <components/stereo/multiview.hpp>
#include <components/stereo/stereomanager.hpp>

#include "postprocessor.hpp"

namespace MWRender
{

    PingPongCull::PingPongCull(PostProcessor* pp)
        : mViewportStateset(new osg::StateSet)
        , mViewport(new osg::Viewport)
        , mPostProcessor(pp)
    {
        mViewportStateset->setAttribute(mViewport);
    }

    PingPongCull::~PingPongCull()
    {
        // Instantiate osg::ref_ptr<> destructor
    }

    void PingPongCull::updateCameraHistory(osgUtil::CullVisitor* cv, unsigned int frameId)
    {
        // A camera that moves further than this in one frame is treated as a cut
        constexpr double maxEyeDistance = 1000.0;

        const osg::Matrixd view = cv->getCurrentCamera()->getViewMatrix();
        // The unjittered projection: the projection jitter only goes into the scene's projectionMatrix uniform, so
        // the reprojection and omw.prevProjectionMatrix stay free of it.
        const osg::Matrixd projection(mPostProcessor->getStateUpdater()->getProjectionMatrix());

        const char* cut = mPostProcessor->consumeCameraCut();
        if (!cut && !mHasHistory)
            cut = "first frame";

        const double eyeDistance
            = (osg::Matrixd::inverse(view).getTrans() - osg::Matrixd::inverse(mHistoryViewMatrix).getTrans()).length();
        const bool jumped = !cut && eyeDistance > maxEyeDistance;
        if (jumped)
            cut = "camera jump";

        if (cut)
        {
            mHistoryViewMatrix = view;
            mHistoryProjectionMatrix = projection;

            if (mPostProcessor->getMotionVectors())
            {
                if (jumped)
                    Log(Debug::Debug) << "Motion vector history reset: camera jump (" << eyeDistance << " units)";
                else
                    Log(Debug::Debug) << "Motion vector history reset: " << cut;
            }
        }

        // Current clip space to world to the previous frame's clip space
        const osg::Matrixd reprojection
            = osg::Matrixd::inverse(view * projection) * mHistoryViewMatrix * mHistoryProjectionMatrix;

        mPostProcessor->getStateUpdater()->setPrevProjectionMatrix(osg::Matrixf(mHistoryProjectionMatrix));
        mPostProcessor->getStateUpdater()->setIsHistoryReset(cut != nullptr);
        mPostProcessor->setCameraHistory(frameId, osg::Matrixf(reprojection), cut != nullptr);

        mHistoryViewMatrix = view;
        mHistoryProjectionMatrix = projection;
        mHasHistory = true;
    }

    void PingPongCull::operator()(osg::Node* node, osgUtil::CullVisitor* cv)
    {
        osgUtil::RenderStage* renderStage = cv->getCurrentRenderStage();
        unsigned frame = cv->getTraversalNumber();
        unsigned frameId = frame % 2;

        if (Stereo::getStereo())
        {
            auto& sm = Stereo::Manager::instance();
            auto view = sm.getEye(cv);
            int index = view == Stereo::Eye::Right ? 1 : 0;
            auto projectionMatrix = sm.computeEyeProjection(index, true);
            mPostProcessor->getStateUpdater()->setProjectionMatrix(projectionMatrix);
        }

        if (!Stereo::getStereo() && (!mHasHistory || frame != mHistoryFrame))
        {
            mHistoryFrame = frame;
            updateCameraHistory(cv, frameId);
            mPostProcessor->updateJitter(frameId);
        }

        mPostProcessor->getStateUpdater()->setViewMatrix(cv->getCurrentCamera()->getViewMatrix());
        mPostProcessor->getStateUpdater()->setPrevViewMatrix(mLastViewMatrix[0]);
        mLastViewMatrix[0] = cv->getCurrentCamera()->getViewMatrix();

        mPostProcessor->getStateUpdater()->setEyePos(cv->getEyePoint());
        mPostProcessor->getStateUpdater()->setEyeVec(cv->getLookVectorLocal());

        if (!mPostProcessor->getFbo(PostProcessor::FBO_Multisample, frameId))
        {
            renderStage->setFrameBufferObject(mPostProcessor->getFbo(PostProcessor::FBO_Primary, frameId));
        }
        else
        {
            renderStage->setMultisampleResolveFramebufferObject(
                mPostProcessor->getFbo(PostProcessor::FBO_Primary, frameId));
            renderStage->setFrameBufferObject(mPostProcessor->getFbo(PostProcessor::FBO_Multisample, frameId));

            // The MultiView patch has a bug where it does not update resolve layers if the resolve framebuffer is
            // changed. So we do blit manually in this case
            if (Stereo::getMultiview() && !renderStage->getDrawCallback())
                Stereo::setMultiviewMSAAResolveCallback(renderStage);
        }

        // The scene FBOs are smaller than the window in stereo and with a resolution scale below 1
        if (Stereo::getStereo() || mPostProcessor->isScaled())
        {
            mViewport->setViewport(0, 0, mPostProcessor->renderWidth(), mPostProcessor->renderHeight());
            renderStage->setViewport(mViewport);
            cv->pushStateSet(mViewportStateset.get());
            traverse(node, cv);
            cv->popStateSet();
        }
        else
            traverse(node, cv);
    }
}
