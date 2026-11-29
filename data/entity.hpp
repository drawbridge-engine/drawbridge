#pragma once
#include <component/component.hpp>
#include <idpool.hpp>
#include <queue>
#include <utils/logger.hpp>
#include <layer.hpp>


// if you see any mention of a component type id, it no longer exists.
// it used to be a uint16_t that represents a component type, 
// which was used for the component map. However, that has since
// been replaced 


namespace Engine {
    
    // an alias so we don't have to keep typing "uint32_t"
    // a uint is definitely large enough btw.
    using EntityID = uint32_t;
    const EntityID NULLID = -1;

    constexpr const char* entityDefaultName = "Unnamed Entity";

    // Entities will just exist in memory in a tree of children and parents.
    // any components can be added and removed to any of them to do whatever 
    // we want.

    // weak_ptr gets usjed a lot here,
    // so just a note because you'll see it a lot:
    // someWeakPtr.lock() returns a shared_ptr 
    // to the object. it doesn't really make sense
    // why the function is actually called lock,
    // and imo it is a bit confusing. just know that
    // it is getting a valid pointer and not locking
    // anything. 

    class Entity : public std::enable_shared_from_this<Entity>, public IEmbeddedResource {
    private:

        // allow this resource to be instantiated multiple times by the resource manager
        const bool isUniqueImpl() const override { return false; }

        static Logging::Logger& log() {
            static Logging::Logger instance("ENTITY");
            return instance;
        }

        // this allocated entity ID.
        EntityID m_id;

        // these would have just been IDs, but accessing them is more efficient
        // this way. this does have the downside that a lot of entities' pointers
        // will be stored in 3 separate places, but pointers aren't very big anyway.
        
        // a weak_ptr is a reference to the object without incrementing.
        // a weak_ptr understands the object might not exist soon.
        
        // parent
        std::weak_ptr<Entity> m_parent;
        // list of children
        EXPORT std::vector<std::weak_ptr<Entity>> m_children;

        // create the entity ID pool
        // responsible for allocating and deallocating IDs
        static IDPool<EntityID> s_entityPool; 
        
        // where the entities that release() is called on are queued in.
        static std::queue<EntityID> s_releaseQueue;

        // the actual release function called.
        void _releaseImpl();

        // release the entities in the release queue
        static void _releaseQueuedEntities();

        // determines if the entity has been released or not.
        bool m_released = false;

        // has this entity been queued to be released?
        bool m_queueReleased = false;

        // basic initialisation
        void _init();
        // remove this instance from the parent's children vector
        void _removeSelfFromParentChildren();

        // constructor with name, copied
        Entity(std::string name) : m_name(std::move(name)) {};

        // if disabling this entity, we should still run all the 
        // update functions for that frame and then let it be disabled on the next.
        // this might be kind of stupid. if this needs to change lmk
        EXPORT bool m_enabled = true;
        // mark if the "enabled" state has changed
        bool m_enabledDirty = false;

        // specifically for any cameras. effectively m_dirty
        // but doesn't reset when the transform matrix gets 
        // computed. just a check to see if the transform
        // was dirty at any point this frame.
        bool m_transformDirty = true;

        // update the enabled state.
        void _updateEnabled();

        // this entity's component map. access a component via a componentTypeID.
        EXPORT std::unordered_map<std::string, std::shared_ptr<IComponent>> m_componentMap;

        // this entity's component queue, for any components that have not been initialised yet.
        // this is required because if an entity is disabled, components will not run init().
        // eventually they need to run init, so put them in a queue. when this entity is enabled
        // again, iterate through this queue and run init().
        std::queue<std::weak_ptr<IComponent>> m_componentInitQueue;

        // run the init function on the queued components
        void _initQueuedComponents();

        // call every update function on all components
        void _updateComponents(double delta);

        // calls every physics update function on all components
        void _updatePhysicsComponents(double delta);

        // call every lateUpdate function on all components
        void _lateUpdateComponents(double delta);

        // call every draw function on all components
        void _drawComponents();

        // poll the behaviour of all components
        static void _pollComponentBehaviours(double delta);

        // polls physics behaviours for all components
        static void _pollPhysicsBehaviours(double delta);

        static void _transformFlagReset();

        // invalidate all the child transforms
        void _invalidateChildTransforms(); 

        // what layer is this on?
        EXPORT LayerID m_layer;

        bool m_isTreeLeaf;

        EXPORT bool m_isRenderable = false;

        // update loop happens in Renderer, allow private function calling from
        // the Renderer class.
        friend class Renderer; 

        friend class ModelDraw;
        // let the transform call _invalidateChildTransforms();
        friend class Transform;

        friend class PhysicsImpl;

        friend class DebugUI;
        
    public:

        void onDeserialise() override {
            _init();

            for (auto& [typeName, component] : m_componentMap) {
                if (!component) continue;

                component->m_entity = this;
                if (component->hasInitRun()) continue;

                if (m_enabled) {
                    component->initImpl();
                } else {
                    m_componentInitQueue.push(component);
                }
            }

            auto children = std::move(m_children);
            m_children.clear();
            auto self = shared_from_this();
            for (const auto& childWeak : children) {
                if (auto child = childWeak.lock()) {
                    child->setParent(self);
                }
            }
        }

        // constructor w/ default name
        Entity() = default;

        // this instance's component map. 
        // stores a string_view of a component, along with a reference to that component.
        std::unordered_map<std::string, std::shared_ptr<IComponent>>& getComponentMap() {
            return m_componentMap;
        }

        // create the entity list (use the id as the key)
        // we DO want a shared_ptr here. if an entity somehow doesn't exist
        // in this list, it will automatically be destroyed. this ensures
        // if an entity exists, it is referenced in this unordered map.
        static std::unordered_map<EntityID, std::shared_ptr<Entity>>& getEntityMap();

        std::vector<std::weak_ptr<Entity>>& getChildren() {
            return m_children;
        }

        const bool isRenderable() { return m_isRenderable; } 

        // get the real transform matrix taking physics interpolation into account
        fm::mat4 getRealMatrix();

        // did we perform a physics calculation this frame?
        bool m_didPhysicsThisTick = true;

        // the transform matrix before any physics calculations.
        fm::mat4 m_physicsGlobalMatrixCache = fm::mat4::identity();

        // should we interpolate physics?
        EXPORT bool m_interpolatePhysics = true;

        // get layer stuff
        const LayerID getLayerID() const { return m_layer; } 
        const Layer* getLayer() const { return LayerRegistry::get().getLayerViaID(m_layer); };
        Layer* getLayer() { return LayerRegistry::get().getLayerViaID(m_layer); }
        
        // set layer via multiple means
        void setLayer(LayerID id,       bool cascade = true);
        void setLayer(std::string name, bool cascade = true);
        void setLayer(Layer* layer,     bool cascade = true); 

        // queue the m_transformDirty var to get reset
        bool m_queueTransformReset = false;

        // was the transform dirty at any point this frame?
        bool wasTransformDirty();

        // this entity's transform. by itself, doesn't actually do anything.
        // only useful when utilised by things such as a rendering component.
        EXPORT Transform transform;

        ~Entity();

        // the root entity-> this will be an object's parent
        // by default. keep in mind, while the entity system is designed
        // to ensure every entity has a parent (except the root), we 
        // should still write code that handles an instance where the
        // entity does not have a parent.
        static std::shared_ptr<Entity> s_root;

        // create and return a new entity
        static std::shared_ptr<Entity> create(std::string name = entityDefaultName);

        // release this shared_ptr. (remove all references of it.)
        void release();
        
        // duplicate this entity
        std::shared_ptr<Entity> duplicate(std::shared_ptr<Entity> newParent = nullptr);

        // a basic entity name.
        EXPORT std::string m_name = entityDefaultName;

        // get an entity via id.
        static Entity* getEntityViaID(EntityID id);

        // get entity id
        EntityID getID();

        // get the parent
        Entity* getParent();

        // get child by index
        Entity* getChildAt(int index);

        // get the number of children
        size_t getChildCount(); 

        // get child by first reference of name. Potentially
        // inefficient if the entity has a lot of children.
        Entity* getChildByName(std::string name);

        // get the index of this entity in it's parent's child vector
        size_t getIndex();

        // set this entity's parent and return this entity
        std::shared_ptr<Entity> setParent(std::shared_ptr<Entity> parent);

        Entity* setParent(Entity* parent);

        // same but with a ref
        std::shared_ptr<Entity> setParent(Entity& parent);

        // add a child and return the pointer to that child
        std::shared_ptr<Entity> addChild(std::shared_ptr<Entity> child);

        Entity& addChild(Entity& child);

        // add a component to this entity->
        // if that entity has a constructor, pass constructor
        // args through as parameters. for example: 
        // auto player = entity->addComponent<Player>("PlayerName", playerHealth, canDoubleJump);
        template <typename T, typename ... Args>
        std::shared_ptr<T> addComponent(Args&& ... targs) {

            // get a typename
            std::string_view typeName = Reflection::getTypenameOf<T>();

            // does this entity already have a component with this type?
            if (getComponent<T>()) {
                log().logError("Entity {} already has a component with type '{}'!", m_name, typeName);
                return nullptr;
            }
            // create the component instance itself.
            // std::forward will just forward the arguments to any
            // constructor present in the given component class.
            auto c = IComponent::create<T>(targs...);
            if (!c) {
                log().logError("Creation of component of type '{}' failed.", typeName);
                return nullptr;
            }
            
            // add the component instance
            return addComponentInstance(c);
        }

        // add an existing component instance
        template <typename T>
        std::shared_ptr<T> addComponentInstance(std::shared_ptr<T> c) {

            // get a typename
            std::string typeName = std::string(Reflection::getTypenameOf<T>());

            // does this entity already have a component with this type?
            if (getComponent<T>()) {
                log().logError("Entity {} already has a component with type '{}'!", m_name, typeName);
                return nullptr;
            }
            // is this component a derivative of IComponent?
            if (!std::is_base_of_v<IComponent, T>) return nullptr;

            // this component belongs to another entity
            if (c->m_entity != nullptr && c->m_entity != this) {
                c->m_entity->template removeComponent<T>();
            }

            // set the component's entity ptr to this 
            c->m_entity = this;

            // move the component to the component map
            m_componentMap[typeName] = std::move(c);

            // no point attempting to run init() if the component's init has already run.
            // this may be true if the component was duplicated.
            if (!m_componentMap[typeName]->hasInitRun()) {
                // if this entity is enabled, run the init function.
                if (m_enabled) {
                    m_componentMap[typeName]->initImpl();
                }
                else {
                    // not enabled, queue the init function for later.
                    m_componentInitQueue.push(m_componentMap[typeName]);
                }   
            }

            // return a pointer to the component we just made.
            // allows for instant assignment.
            // (auto c = e->addComponent<Component>(), c is the component) 
            return std::static_pointer_cast<T>(m_componentMap[typeName]);
        }

        // get a component from the entity->
        template <typename T>
        std::shared_ptr<T> getComponent() {

            // try find a component with the type given in the component man
            auto it = m_componentMap.find(std::string(Reflection::getFullTypenameOf<T>()));
            if (it != m_componentMap.end()) {
                // component found
                
                // we know what type of component this is
                // (static cast is much cheaper than dynamic_cast)
                return std::static_pointer_cast<T>(it->second);
            }

            // no component was found.
            return nullptr;
        }

        // remove a component from 
        template <typename T> 
        void removeComponent() {

            // try find the component
            auto it = m_componentMap.find(std::string(Reflection::getFullTypenameOf<T>()));
            if (it != m_componentMap.end()) {

                // component found. get a pointer to it
                auto c = m_componentMap[it->first];

                // call the destroy function
                c->onDestroy();
                // just in case the entity isn't destroyed, unhook it
                // from the entity->
                c->m_entity = nullptr;

                // erase the component from the map.
                // if there are no shared_ptrs to this component,
                // it will just automatically deallocate.
                m_componentMap.erase(it);
                return; 
            }
            // no component was found.
            log().logError("No component of that type was found on Entity {}", m_name);
        }

        // return if this entity is enabled or not
        bool isEnabled();

        // queue this entity to change it's enabled state at the end of the frame.
        void setEnabled(bool enabled);

        // force the entity to change it's enabled state immediately.
        void forceSetEnabled(bool enabled);

    };

}