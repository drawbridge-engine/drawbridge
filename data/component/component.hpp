#pragma once
#include <unordered_map>
#include <iostream>
#include <memory>
#include <cstdint>
#include <transform.hpp>
#include <utils/logger.hpp>
#include <layer.hpp>
#include <material.hpp>
#include <reflectable.hpp>

namespace Engine {

    // forward declaration to prevent
    // circular dependency issues.
    // in any component cpp file,
    // remember to include <entity.hpp>
    class Entity;


    // Component interface / abstract class.
    // Components are assigned to entities
    // and stored in a component map.
    // The components are kept track of via the
    // ComponentTypeID value. This value is 
    // assigned via a static template function.
    // More on that below

    class IComponent : public IEmbeddedResource {
    private:

        // pointer to a specialised duplicate function
        using duplFn = std::shared_ptr<IComponent>(*)(const IComponent&, std::shared_ptr<Entity>);
        duplFn m_duplicateFn;

        // always returns false for base components.
        // components like ModelDraw override this
        // to return true.
        virtual const bool canDrawImpl() const { return false; }

        // component logger.
        static Logging::Logger& log() {
            static Logging::Logger instance("COMPONENT");
            return instance;
        }

        // implicit duplicate function. T is derivative.
        template <typename T>
        static std::shared_ptr<IComponent> _duplicateImpl(const IComponent& base, std::shared_ptr<Entity> newEntity) {
            
            // copy the component
            auto c = std::make_shared<T>(static_cast<const T&>(base));

            // set the new component ptr
            c->m_entity = newEntity.get();

            // done
            return c;
        }

        // a ptr to this component's entity
        Entity* m_entity = nullptr;

        // has this component's init() been run?
        bool m_hasInit = false;

    protected:

        // ignore this
        static inline std::string_view _reflectionName = "IComponent";
        static inline const std::vector<ReflectableField>& (*_reflectionFieldQuery)() = nullptr;

        // init() is called when the component is added to an entity, once.
        virtual void init() {};
        
        // actual physics update function
        virtual void physicsUpdate(double delta) {};

    public:

        template <typename T, typename ... Args>
        static inline std::shared_ptr<T> create(Args&& ... targs) {

            // check if T is a derivative of IComponent
            if (!std::is_base_of_v<IComponent, T>) {
                log().logError("{} is not a derivative of {}!", Reflection::getTypenameOf<T>(), Reflection::getTypenameOf<IComponent>());
                return nullptr;
            }

            auto c = std::make_unique<T>(std::forward<Args>(targs)...);
            // set the component's duplicate function specialisation (mouthful)
            c->m_duplicateFn = &_duplicateImpl<T>;
            // set the type descriptor
            c->setTypeDescriptor(&Reflection::TypeInfo<T>().descriptor);
            // component creation done.
            return c;
        }

        // duplicate this component
        std::shared_ptr<IComponent> duplicate(std::shared_ptr<Entity> newEntity) const;

        // marks if this instance should render or not 
        // (given it can even be rendered)
        EXPORT bool m_render = true;

        // returns if the init function has been run yet.
        bool hasInitRun(); 

        virtual ~IComponent() = default; 

        // we don't want the entity to be written to
        Entity* getEntity();
        // const getter instead
        const Entity* getEntity() const;

        // we use this to make it look nicer syntactically.
        // this enables us to use entity->doSomething()
        // without entity being writable. just feels nicer to use.
        #define entity this->getEntity()

        // makes it a bit easier to run the base initialiser
        #define baseinit IComponent::init()
        
        // external init function. this is the externally visible
        // init function. used so each component does not have to call
        // the base init to have m_hasInit set to true, while calling
        // init will still set it to true. useful!
        void initImpl() {
            // set hasInit to true
            m_hasInit = true;
            // run the init function
            init();
        }


        // virtual basic behaviour functions.

        // update is obvious, called once per frame. delta time is passed through.
        // i know unity does not pass through delta time, but engines like 
        // cocos2d-x and godot do this, and it's helpful in those. 
        virtual void update(double delta) {};

        // lateUpdate is the second stage of update and all lateUpdate functions
        // are called after all update functions are finished calling.
        virtual void lateUpdate(double delta) {};

        // physics update calls an update every 50ms (same as minecraft yippee)
        void physicsUpdateImpl(double delta);

        // called right before the object gets destroyed. (or dereferenced, 
        // the object won't be destroyed if there is a shared_ptr to it.
        // this function will still run in that scenario though. don't store
        // a shared_ptr to any component.)
        virtual void onDestroy() {};

        // does this component have the ability to draw?
        // do not override canDrawImpl unless you know how
        // render commands work
        const bool canDraw() const { return canDrawImpl(); }

        // allow the Entity class full access to a component's functions.
        friend class Entity;

    };
}
/*
// use this instead of "public:" in components
#define component_public \
    public: \
        friend void Engine::initialiseReflectionData(); \
\
    protected: \
        static inline std::string_view _reflectionName = ""; \
        static inline const std::vector<Engine::ReflectableField>& (*_reflectionFieldQuery)() = nullptr; \
\
    public: \
        std::string_view getTypename() const override { \
            if (!_reflectionName.empty()) return _reflectionName; \
\
            return "UninitialisedComponent"; \
        } \
        std::vector<std::pair<ReflectableField, void*>> getFields() override { \
            using ComponentType = std::decay_t<std::remove_pointer_t<decltype(this)>>; \
            std::vector<std::pair<ReflectableField, void*>> _; \
            if (!_reflectionFieldQuery) return _; \
            auto& fields = _reflectionFieldQuery(); \
            for (Engine::ReflectableField field : fields) { \
                auto typedPtr = Reflection::getFieldPtr<ComponentType>(this, field); \
                void* genericVoidPtr = const_cast<void*>(static_cast<const void*>(typedPtr)); \
                _.push_back(std::make_pair(field, genericVoidPtr)); \
            } \
            return _; \
        } public

// if you don't like how long component_public is
#define cpublic component_public
*/