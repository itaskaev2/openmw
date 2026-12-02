#ifndef OPENMW_MWRENDER_MOTIONVECTORPASS_H
#define OPENMW_MWRENDER_MOTIONVECTORPASS_H

#include <array>
#include <atomic>

#include <osg/FrameBufferObject>
#include <osg/Matrixf>
#include <osg/Program>
#include <osg/StateSet>
#include <osg/Texture>
#include <osg/Uniform>
#include <osg/Viewport>

namespace Shader
{
    class ShaderManager;
}

namespace MWRender
{
    class PingPongCanvas;

    // Fills the camera motion vector texture from the opaque depth: one fullscreen pass that reprojects every pixel
    // into the previous frame. Only camera motion is covered; first-person pixels move with the camera and get zero.
    class MotionVectorPass
    {
    public:
        MotionVectorPass(Shader::ShaderManager& shaderManager);

        // Called from the cull traversal for the frame that will draw with these resources
        void setFrameData(size_t frameId, osg::FrameBufferObject* fbo, osg::Texture* depth,
            osg::Texture* firstPersonDepth, const osg::Matrixf& reprojection, bool historyReset);

        // Called from the draw traversal after the first-person depth was copied for this frame
        void setFirstPersonDepthFrame(unsigned int frameNumber) { mFirstPersonDepthFrame = frameNumber; }

        void draw(const PingPongCanvas& canvas, osg::RenderInfo& renderInfo, osg::State& state, osg::GLExtensions* ext,
            size_t frameId) const;

    private:
        struct Frame
        {
            osg::ref_ptr<osg::FrameBufferObject> mFbo;
            osg::ref_ptr<osg::StateSet> mStateSet;
            osg::ref_ptr<osg::Viewport> mViewport;
            osg::ref_ptr<osg::Uniform> mReprojection;
            osg::ref_ptr<osg::Uniform> mHistoryReset;
            osg::ref_ptr<osg::Uniform> mFirstPersonValid;
            osg::Texture* mDepth = nullptr;
            osg::Texture* mFirstPersonDepth = nullptr;
        };

        osg::ref_ptr<osg::Program> mProgram;
        std::array<Frame, 2> mFrames;
        std::atomic<unsigned int> mFirstPersonDepthFrame{ ~0u };
    };
}

#endif
