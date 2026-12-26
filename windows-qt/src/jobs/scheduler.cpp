#include "scheduler.h"
#include "platform/runtime-diagnostics.h"
#include <QScopedValueRollback>
#include <QThread>
#include <QtConcurrent>
#include <algorithm>
#include <stdexcept>

namespace compositor {
Scheduler::Scheduler(QObject *parent,int concurrency,qint64 budget):QObject(parent),concurrency_(concurrency),budget_(budget){if(concurrency<1||budget<1)throw std::runtime_error("Invalid scheduler limits");pool_.setMaxThreadCount(concurrency);}
Scheduler::~Scheduler(){closing_=true;for(auto &job:queue_)job->cancel->store(true);for(auto &[id,active]:active_){Q_UNUSED(id);active.job->cancel->store(true);active.watcher->disconnect(this);}for(auto &[id,active]:active_){Q_UNUSED(id);active.watcher->future().waitForFinished();}}
quint64 Scheduler::submit(const QString &owner,const QString &label,qint64 reservation,Work work,Completion completion,Priority priority){
    if(QThread::currentThread()!=thread())throw std::runtime_error("Scheduler submission must use its owning thread");
    if(closing_||reservation<0||reservation>budget_||pending()>=16)throw std::runtime_error("Background task admission refused");
    const auto id=++serial_;queue_.push_back(std::make_shared<Job>(Job{id,owner,label,reservation,std::move(work),std::move(completion),std::make_shared<std::atomic_bool>(false),priority}));pump();if(changed)changed();return id;
}
void Scheduler::cancel(quint64 id){if(QThread::currentThread()!=thread())throw std::runtime_error("Scheduler cancellation must use its owning thread");for(auto &job:queue_)if(job->id==id)job->cancel->store(true);if(active_.contains(id))active_[id].job->cancel->store(true);pump();if(changed)changed();}
void Scheduler::cancelOwner(const QString &owner){if(QThread::currentThread()!=thread())throw std::runtime_error("Scheduler cancellation must use its owning thread");for(auto &job:queue_)if(job->owner==owner)job->cancel->store(true);for(auto &[id,active]:active_){Q_UNUSED(id);if(active.job->owner==owner)active.job->cancel->store(true);}pump();if(changed)changed();}
void Scheduler::deliver(const std::shared_ptr<Job> &job,const Result &result){
    if(!result.error.isEmpty())RuntimeDiagnostics::record(result.cancelled?"info":"error",result.cancelled?"task.cancelled":"task.failed",result.error,{{QStringLiteral("operation"),job->label},{QStringLiteral("job"),double(job->id)}});
    if(auto it=tracked_.find(job->id);it!=tracked_.end()){
        if(result.cancelled||!result.error.isEmpty()){
            failed_.push_back({job->id,job->owner,job->label,false,result.cancelled,-1,it->second.command});
            if(failed_.size()>16)failed_.pop_front();
        }
        tracked_.erase(it);
    }
    // Finished watchers are deleted on a later event turn. Release captured
    // snapshots and candidate pages before reporting this task as idle.
    auto completion=std::move(job->completion);job->work={};
    try{if(completion)completion(result);}catch(const std::exception &error){RuntimeDiagnostics::record("error","task.completion_failed",QString::fromUtf8(error.what()),{{QStringLiteral("operation"),job->label}});if(completionError)completionError(QString::fromUtf8(error.what()));}catch(...){RuntimeDiagnostics::record("error","task.completion_failed",QStringLiteral("Unknown completion failure"),{{QStringLiteral("operation"),job->label}});if(completionError)completionError(QStringLiteral("Task completion failed"));}
}
void Scheduler::track(quint64 id,const QString &command,std::shared_ptr<std::atomic_int> progress){
    if(active_.contains(id)||std::any_of(queue_.begin(),queue_.end(),[id](auto &j){return j->id==id;}))
        tracked_[id]={command,std::move(progress)};
}
void Scheduler::dismiss(quint64 id){
    std::erase_if(failed_,[id](const Status &task){return task.id==id;});
}
std::vector<Scheduler::Status> Scheduler::tasks()const{
    std::vector<Status> result;
    for(const auto &[id,a]:active_)result.push_back({id,a.job->owner,a.job->label,true,a.job->cancel->load()});
    for(const auto &j:queue_)result.push_back({j->id,j->owner,j->label,false,j->cancel->load()});
    for(auto &task:result)if(auto it=tracked_.find(task.id);it!=tracked_.end()&&it->second.progress)
        task.progress=it->second.progress->load();
    result.insert(result.end(),failed_.begin(),failed_.end());
    return result;
}
void Scheduler::pump(){
    if(closing_||pumping_)return;
    const QScopedValueRollback<bool> pumping(pumping_,true);
    for(;;){
        // Completion callbacks may submit or cancel more work. Do not retain
        // a queue iterator across delivery, and let this pump handle reentry.
        const auto cancelled=std::find_if(queue_.begin(),queue_.end(),[](const auto &job){return job->cancel->load();});
        if(cancelled!=queue_.end()){auto job=*cancelled;queue_.erase(cancelled);deliver(job,{{},QString(),true});continue;}
        if(active_.size()>=size_t(concurrency_)||queue_.empty())break;
        auto it=queue_.end();for(auto candidate=queue_.begin();candidate!=queue_.end();++candidate){const auto &job=*candidate;if(job->reservation>budget_-reserved_)continue;if(it==queue_.end()||job->priority>(*it)->priority||(job->priority==(*it)->priority&&(*it)->owner==lastOwner_&&job->owner!=lastOwner_))it=candidate;}
        if(it==queue_.end())break;auto job=*it;queue_.erase(it);lastOwner_=job->owner;reserved_+=job->reservation;
        auto *watcher=new QFutureWatcher<Result>(this);active_[job->id]={job,watcher};
        QObject::connect(watcher,&QFutureWatcher<Result>::finished,this,[this,watcher,job]{auto result=watcher->result();result.cancelled|=job->cancel->load();reserved_-=job->reservation;active_.erase(job->id);watcher->deleteLater();deliver(job,result);pump();if(changed)changed();});
        watcher->setFuture(QtConcurrent::run(&pool_,[job]{Result result;if(job->cancel->load()){result.cancelled=true;return result;}try{result.value=job->work(job->cancel);}catch(const std::exception &error){result.error=QString::fromUtf8(error.what());}catch(...){result.error=QStringLiteral("Unknown worker failure");}result.cancelled=job->cancel->load();return result;}));
    }
}
}
