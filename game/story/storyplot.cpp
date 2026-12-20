#include "storyplot.h"

namespace {
QJsonArray cameraArgs(Vec3 eye, Vec3 target, const QString &room)
{
    QJsonArray args{eye.x, eye.y, eye.z, target.x, target.y, target.z};
    if (!room.isEmpty())
        args.append(room);
    return args;
}
}

void StorySequence::say(const QString &speaker, const QString &text)
{
    m_script.steps.append(StoryStep{StoryStep::Line, {speaker, text}, {}});
}

void StorySequence::command(const QString &name, QJsonArray args)
{
    m_script.steps.append(StoryStep{StoryStep::Command, {}, {name, std::move(args), {}}});
}

void StorySequence::action(std::function<void()> fn)
{
    m_script.steps.append(StoryStep{StoryStep::Command, {}, {"action", {}, std::move(fn)}});
}

void StorySequence::select(std::initializer_list<Option> options)
{
    StoryStep step;
    step.kind = StoryStep::Command;
    step.command.name = "select";
    for (const auto &[text, compose] : options) {
        step.command.args.append(text);
        StoryScript branch;
        StorySequence sequence(branch);
        compose(sequence);
        step.branches.append(std::move(branch.steps));
    }
    m_script.steps.append(std::move(step));
}

void StorySequence::portrait(const QString &speaker, const QString &image)
{
    command("showPortraits", {QJsonValue(QJsonArray{speaker, image})});
}

void StorySequence::cg(const QString &image, const QString &transition)
{
    command("showCg", {image, transition});
}

void StorySequence::camera(Vec3 eye, Vec3 target, const QString &room)
{
    command("setCamera", cameraArgs(eye, target, room));
}

void StorySequence::teleport(Vec3 eye, Vec3 target, const QString &room)
{
    command("teleport", cameraArgs(eye, target, room));
}

StoryScript StoryPlot::script(const QString &module) const
{
    StoryScript result;
    result.id = id();
    result.key = result.id + ':' + module;
    result.title = result.id + " / " + module;
    StorySequence steps(result);
    compose(module, steps);
    return result;
}
