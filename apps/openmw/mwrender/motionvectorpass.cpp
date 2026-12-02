#include "motionvectorpass.hpp"

#include <components/shader/shadermanager.hpp>

#include "pingpongcanvas.hpp"

namespace MWRender
{
    MotionVectorPass::MotionVectorPass(Shader::ShaderManager& shaderManager)
    {
        auto vertex = shaderManager.getShader("fullscreen_tri.vert", {});
        auto fragment = shaderManager.getShader("motion_vectors.frag", {});
        mProgram = shaderManager.getProgram(std::move(vertex), std::move(fragment));

        for (auto& frame : mFrames)
        {
            frame.mStateSet = new osg::StateSet;
            frame.mStateSet->setAttributeAndModes(mProgram);
            frame.mStateSet->addUniform(new osg::Uniform("depthTex", 0));
            frame.mStateSet->addUniform(new osg::Uniform("firstPersonDepthTex", 1));

            frame.mReprojection = new osg::Uniform("reprojectionMatrix", osg::Matrixf());
            frame.mHistoryReset = new osg::Uniform("historyReset", true);
            frame.mFirstPersonValid = new osg::Uniform("firstPersonValid", false);
            frame.mStateSet->addUniform(frame.mReprojection);
            frame.mStateSet->addUniform(frame.mHistoryReset);
            frame.mStateSet->addUniform(frame.mFirstPersonValid);

            frame.mViewport = new osg::Viewport;
        }
    }

    void MotionVectorPass::setFrameData(size_t frameId, osg::FrameBufferObject* fbo, osg::Texture* depth,
        osg::Texture* firstPersonDepth, const osg::Matrixf& reprojection, bool historyReset)
    {
        Frame& frame = mFrames[frameId];

        frame.mFbo = fbo;
        if (!fbo)
            return;

        if (frame.mDepth != depth)
        {
            frame.mDepth = depth;
            frame.mStateSet->setTextureAttribute(0, depth);
        }

        if (frame.mFirstPersonDepth != firstPersonDepth)
        {
            frame.mFirstPersonDepth = firstPersonDepth;
            frame.mStateSet->setTextureAttribute(1, firstPersonDepth);
        }

        const osg::Texture* target
            = fbo->getAttachment(osg::FrameBufferObject::BufferComponent::COLOR_BUFFER0).getTexture();
        frame.mViewport->setViewport(0, 0, target->getTextureWidth(), target->getTextureHeight());

        frame.mReprojection->set(reprojection);
        frame.mHistoryReset->set(historyReset);
    }

    void MotionVectorPass::draw(const PingPongCanvas& canvas, osg::RenderInfo& renderInfo, osg::State& state,
        osg::GLExtensions* ext, size_t frameId) const
    {
        const Frame& frame = mFrames[frameId];
        if (!frame.mFbo)
            return;

        // The first-person depth is only copied on frames that draw first-person geometry
        frame.mFirstPersonValid->set(mFirstPersonDepthFrame == state.getFrameStamp()->getFrameNumber());

        frame.mFbo->apply(state, osg::FrameBufferObject::DRAW_FRAMEBUFFER);
        state.pushStateSet(frame.mStateSet);
        state.apply();
        frame.mViewport->apply(state);

        canvas.drawGeometry(renderInfo);

        state.popStateSet();
        state.apply();

        ext->glBindFramebuffer(
            GL_FRAMEBUFFER_EXT, state.getGraphicsContext() ? state.getGraphicsContext()->getDefaultFboId() : 0);
    }
}
