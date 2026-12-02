#ifndef OPENMW_MWRENDER_POSTPROCESSOR_H
#define OPENMW_MWRENDER_POSTPROCESSOR_H

#include <array>
#include <atomic>
#include <string>
#include <unordered_map>
#include <vector>

#include <filesystem>

#include <osg/Camera>
#include <osg/FrameBufferObject>
#include <osg/Group>
#include <osg/Texture2D>
#include <osg/Vec2i>

#include <osgViewer/Viewer>

#include <components/debug/debuglog.hpp>
#include <components/fx/stateupdater.hpp>
#include <components/fx/technique.hpp>
#include <components/misc/strings/algorithm.hpp>

#include "opaqueblit.hpp"
#include "pingpongcanvas.hpp"
#include "transparentpass.hpp"

#include <memory>

namespace osgViewer
{
    class Viewer;
}

namespace Stereo
{
    class MultiviewFramebuffer;
}

namespace VFS
{
    class Manager;
}

namespace Shader
{
    class ShaderManager;
}

namespace MWRender
{
    class RenderingManager;
    class Water;
    class PingPongCull;
    class PingPongCanvas;
    class TransparentDepthBinCallback;
    class DistortionCallback;
    class MotionVectorPass;

    class PostProcessor : public osg::Group
    {
    public:
        using FBOArray = std::array<osg::ref_ptr<osg::FrameBufferObject>, 8>;
        using TextureArray = std::array<osg::ref_ptr<osg::Texture>, 9>;
        using TechniqueList = std::vector<std::shared_ptr<Fx::Technique>>;

        enum TextureIndex
        {
            Tex_Scene,
            Tex_Scene_LDR,
            Tex_Depth,
            Tex_OpaqueDepth,
            Tex_Normal,
            Tex_Distortion,
            Tex_OpaqueColor,
            // Only created while motion vectors are requested
            Tex_MotionVectors,
            Tex_FirstPersonDepth,
        };

        enum FBOIndex
        {
            FBO_Primary,
            FBO_Multisample,
            FBO_FirstPerson,
            FBO_OpaqueDepth,
            FBO_Intercept,
            FBO_Distortion,
            // Only created while motion vectors are requested
            FBO_MotionVectors,
            FBO_FirstPersonDepth,
        };

        enum TextureUnits
        {
            Unit_LastShader = 0,
            Unit_LastPass,
            Unit_Depth,
            Unit_EyeAdaptation,
            Unit_Normals,
            Unit_Distortion,
            Unit_MotionVectors,
            Unit_NextFree
        };

        enum Status
        {
            Status_Error,
            Status_Toggled,
            Status_Unchanged
        };

        PostProcessor(
            RenderingManager& rendering, osgViewer::Viewer* viewer, osg::Group* rootNode, const VFS::Manager* vfs);

        ~PostProcessor();

        void setupTransparentBin(const Water* water);

        void traverse(osg::NodeVisitor& nv) override;

        osg::ref_ptr<osg::FrameBufferObject> getFbo(FBOIndex index, unsigned int frameId)
        {
            return mFbos[frameId][index];
        }

        osg::ref_ptr<osg::Texture> getTexture(TextureIndex index, unsigned int frameId)
        {
            return mTextures[frameId][index];
        }

        osg::ref_ptr<osg::FrameBufferObject> getPrimaryFbo(unsigned int frameId)
        {
            return mFbos[frameId][FBO_Multisample] ? mFbos[frameId][FBO_Multisample] : mFbos[frameId][FBO_Primary];
        }

        osg::ref_ptr<osg::Camera> getHUDCamera() { return mHUDCamera; }

        osg::ref_ptr<Fx::StateUpdater> getStateUpdater() { return mStateUpdater; }

        const TechniqueList& getTechniques() { return mTechniques; }

        const TechniqueList& getTemplates() const { return mTemplates; }

        const auto& getTechniqueFiles() const { return mTechniqueFiles; }

        void resize();

        Status enableTechnique(std::shared_ptr<Fx::Technique> technique, std::optional<int> location = std::nullopt);

        Status disableTechnique(std::shared_ptr<Fx::Technique> technique, bool dirty = true);

        bool getSupportsNormalsRT() const { return mNormalsSupported; }

        template <class T>
        void setUniform(std::shared_ptr<Fx::Technique> technique, const std::string& name, const T& value)
        {
            if (!isEnabled())
                return;

            auto it = technique->findUniform(name);

            if (it == technique->getUniformMap().end())
                return;

            if ((*it)->mStatic)
            {
                Log(Debug::Warning) << "Attempting to set a configration variable [" << name << "] as a uniform";
                return;
            }

            (*it)->setValue(value);
        }

        std::optional<size_t> getUniformSize(std::shared_ptr<Fx::Technique> technique, const std::string& name)
        {
            auto it = technique->findUniform(name);

            if (it == technique->getUniformMap().end())
                return std::nullopt;

            return (*it)->getNumElements();
        }

        bool isTechniqueEnabled(const std::shared_ptr<Fx::Technique>& technique) const;

        void setExteriorFlag(bool exterior) { mExteriorFlag = exterior; }

        void setUnderwaterFlag(bool underwater) { mUnderwater = underwater; }

        void toggleMode();

        std::shared_ptr<Fx::Technique> loadTechnique(VFS::Path::NormalizedView path, bool loadNextFrame = false);
        std::shared_ptr<Fx::Technique> loadTechnique(std::string_view name, bool loadNextFrame = false);

        TechniqueList getChain();

        bool isEnabled() const { return mUsePostProcessing; }

        void disable();

        void enable();

        void setRenderTargetSize(int width, int height)
        {
            mWidth = width;
            mHeight = height;
        }

        void disableDynamicShaders();

        int renderWidth() const;
        int renderHeight() const;

        // True when the scene renders below the window size and is upscaled to it.
        bool isScaled() const;

        float getResolutionScale() const { return mRequestedResolutionScale; }

        // Applied on the next update traversal, so it may be called from a Lua thread.
        void setResolutionScale(float scale);

        void triggerShaderReload();

        // Camera motion vectors (RG16F at render size, prevUV = uv + value, UV units) for internal users such as an
        // upscaler. GL texture orientation, y up: row 0 is the bottom row, as in the colour and depth textures.
        // Techniques ask for them with pass_motion_vectors. Applied on the next update traversal.
        void setMotionVectorsRequested(bool requested);

        bool getMotionVectors() const { return mMotionVectors; }

        osg::ref_ptr<osg::Texture> getMotionVectorTexture(unsigned int frameId)
        {
            return getTexture(Tex_MotionVectors, frameId);
        }

        // Sub-pixel projection jitter for internal users such as an upscaler: Halton(2,3) offsets in render pixels.
        // Techniques ask for it with jitter = true. Applied on the next update traversal.
        void setJitterRequested(bool requested);

        bool getJitter() const { return mJitter; }

        // The offset the frame with this frameId was drawn with, in render pixels, GL orientation (x right, y up):
        // the scene's content moves by this amount. Zero when that frame was not jittered.
        osg::Vec2f getJitterOffset(unsigned int frameId) const { return mJitterOffset[frameId]; }

        unsigned int getJitterPhaseCount() const { return mJitterPhases; }

        // Called by the scene cull once per frame, before the scene is culled
        void updateJitter(unsigned int frameId);

        // A camera cut (teleport, cell change, view switch, resize) drops the motion history on the next frame.
        // The reason must be a string literal; the first one of a frame is kept.
        void notifyCameraCut(const char* reason)
        {
            const char* none = nullptr;
            mCameraCut.compare_exchange_strong(none, reason);
        }

        const char* consumeCameraCut() { return mCameraCut.exchange(nullptr); }

        // Called by the scene cull with the reprojection from this frame's clip space to the previous frame's
        void setCameraHistory(unsigned int frameId, const osg::Matrixf& reprojection, bool historyReset);

        bool isHistoryReset(unsigned int frameId) const { return mHistoryReset[frameId]; }

        // Called from the draw traversal when the first-person depth was copied for this frame
        void setFirstPersonDepthFrame(unsigned int frameNumber);

        bool mEnableLiveReload = false;

        void loadChain();
        void saveChain();

    private:
        void populateTechniqueFiles();

        size_t frame() const { return mViewer->getFrameStamp()->getFrameNumber(); }

        void createObjectsForFrame(size_t frameId);

        void dirtyTechniques(bool dirtyAttachments = false);

        void update(size_t frameId);

        void reloadIfRequired();

        void updateLiveReload();

        void cull(unsigned frameId, osgUtil::CullVisitor* cv);

        unsigned int computeJitterPhaseCount() const;

        void logJitter();

        osg::ref_ptr<osg::Group> mRootNode;
        osg::ref_ptr<osg::Camera> mHUDCamera;

        std::array<TextureArray, 2> mTextures;
        std::array<FBOArray, 2> mFbos;

        TechniqueList mTechniques;
        TechniqueList mTemplates;
        TechniqueList mQueuedTemplates;
        TechniqueList mInternalTechniques;

        std::unordered_set<VFS::Path::Normalized, VFS::Path::Hash, std::equal_to<>> mTechniqueFiles;

        RenderingManager& mRendering;
        osgViewer::Viewer* mViewer;
        const VFS::Manager* mVFS;

        size_t mDirtyFrameId = 0;
        size_t mLastFrameNumber = 0;
        double mLastSimulationTime = 0.0;

        bool mDirty = false;
        bool mReload = true;
        bool mTriggerShaderReload = false;
        bool mUsePostProcessing = false;

        bool mUBO = false;
        bool mHDR = false;
        bool mNormals = false;
        bool mUnderwater = false;
        bool mPassLights = false;
        bool mPrevNormals = false;
        bool mExteriorFlag = false;
        bool mNormalsSupported = false;
        bool mPrevPassLights = false;
        bool mMotionVectors = false;
        bool mTechniqueMotionVectors = false;
        bool mMotionVectorsSupported = false;
        std::atomic<bool> mMotionVectorsRequested = false;
        std::atomic<const char*> mCameraCut = nullptr;
        std::array<osg::Matrixf, 2> mReprojection;
        std::array<bool, 2> mHistoryReset = { true, true };
        bool mJitter = false;
        bool mTechniqueJitter = false;
        bool mJitterSupported = false;
        bool mJitterApplied = false;
        bool mJitterWarned = false;
        std::atomic<bool> mJitterRequested = false;
        unsigned int mJitterPhases = 8;
        unsigned int mJitterFrame = 0;
        osg::Vec2i mJitterLoggedSize;
        osg::Vec2f mPrevJitter;
        std::array<osg::Vec2f, 2> mJitterOffset;

        int mGLSLVersion;
        int mWidth;
        int mHeight;
        int mSamples;
        float mResolutionScale;
        std::atomic<float> mRequestedResolutionScale;

        osg::ref_ptr<Fx::StateUpdater> mStateUpdater;
        osg::ref_ptr<PingPongCull> mPingPongCull;
        std::array<osg::ref_ptr<PingPongCanvas>, 2> mCanvases;
        osg::ref_ptr<TransparentDepthBinCallback> mTransparentDepthPostPass;
        osg::ref_ptr<OpaqueColorBinCallback> mOpaqueColorResolve;
        osg::ref_ptr<DistortionCallback> mDistortionCallback;
        std::unique_ptr<MotionVectorPass> mMotionVectorPass;

        Fx::DispatchArray mTemplateData;
    };
}

#endif
